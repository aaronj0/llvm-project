//===------------------------- LLJITTest.cpp -----------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "llvm/ExecutionEngine/Orc/LLJIT.h"
#include "OrcTestCommon.h"
#include "llvm/ExecutionEngine/Orc/AbsoluteSymbols.h"
#include "llvm/ExecutionEngine/Orc/ObjectLinkingLayer.h"
#include "llvm/IR/BasicBlock.h"
#include "llvm/IR/Constants.h"
#include "llvm/IR/DerivedTypes.h"
#include "llvm/IR/Function.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/LLVMContext.h"
#include "llvm/IR/Module.h"
#include "llvm/IR/Type.h"
#include "llvm/Support/TargetSelect.h"
#include "llvm/TargetParser/Host.h"
#include "llvm/TargetParser/Triple.h"
#include "llvm/Testing/Support/Error.h"
#include "gtest/gtest.h"

using namespace llvm;
using namespace llvm::orc;

namespace {

// Compile and run a trivial module through J and check it returns 42. The
// function is marked nounwind so the Win64 backend does not emit .pdata/.xdata
// unwind info: that info carries image-base-relative (ADDR32NB) relocations
// which would require __ImageBase to be defined -- something a bare
// ObjectLinkingLayer (no COFFPlatform) does not provide.
static void compileRunAndCheck42(LLJIT &J) {
  auto Ctx = std::make_unique<LLVMContext>();
  auto M = std::make_unique<Module>("<test>", *Ctx);
  M->setDataLayout(J.getDataLayout());

  // int f() { return 42; }
  auto *Int32Ty = Type::getInt32Ty(*Ctx);
  auto *F = Function::Create(FunctionType::get(Int32Ty, false),
                             Function::ExternalLinkage, "f", M.get());
  F->setDoesNotThrow();
  IRBuilder<> B(BasicBlock::Create(*Ctx, "entry", F));
  B.CreateRet(ConstantInt::get(Int32Ty, 42));

  ASSERT_THAT_ERROR(
      J.addIRModule(ThreadSafeModule(std::move(M), std::move(Ctx))),
      Succeeded());

  auto FSym = J.lookup("f");
  ASSERT_THAT_EXPECTED(FSym, Succeeded());

  auto *FPtr = FSym->toPtr<int (*)()>();
  EXPECT_EQ(FPtr(), 42);
}

// Build an LLJIT that uses the per-JITDylib-colocating slab allocator with the
// host's default linker, then compile and run a trivial module through it. On
// hosts where JITLink is the default (ELF/MachO) this exercises the slab
// allocator end to end; on hosts that still default to RuntimeDyld (COFF today)
// the allocator is constructed but unused, so this confirms the opt-in does no
// harm there.
#if defined(_AIX)
TEST(LLJITTest, DISABLED_ColocatingSlabAllocator) {
#else
TEST(LLJITTest, ColocatingSlabAllocator) {
#endif
  InitializeNativeTarget();
  InitializeNativeTargetAsmPrinter();

  auto J = LLJITBuilder().setColocatingSlabAllocator().create();
  if (!J) {
    // No JIT support for the host (or native target not built in).
    consumeError(J.takeError());
    GTEST_SKIP() << "Could not create an LLJIT for the host";
  }

  compileRunAndCheck42(**J);
}

// Force the JITLink ObjectLinkingLayer regardless of the host's default linker,
// so that on COFF (which otherwise uses RuntimeDyld and would ignore a
// JITLinkMemoryManager) the colocating slab allocator is actually used. This is
// the configuration that the eventual COFF-defaults-to-JITLink flip will make
// the default.
TEST(LLJITTest, ColocatingSlabAllocatorForcesJITLink) {
  InitializeNativeTarget();
  InitializeNativeTargetAsmPrinter();

  // JITLink's COFF backend only supports x86-64.
  Triple TT(sys::getProcessTriple());
  if (!TT.isOSBinFormatCOFF() || TT.getArch() != Triple::x86_64)
    GTEST_SKIP() << "JITLink-forced test only runs on COFF/x86-64 hosts";

  auto J =
      LLJITBuilder()
          .setColocatingSlabAllocator()
          .setObjectLinkingLayerCreator(
              [](ExecutionSession &ES, jitlink::JITLinkMemoryManager &MemMgr)
                  -> Expected<std::unique_ptr<ObjectLayer>> {
                return std::make_unique<ObjectLinkingLayer>(ES, MemMgr);
              })
          .create();
  if (!J) {
    consumeError(J.takeError());
    GTEST_SKIP() << "Could not create a JITLink-based LLJIT for the host";
  }

  compileRunAndCheck42(**J);
}

static int InitFunctionRuns = 0;
static int DeInitFunctionRuns = 0;
static void countInitFunctionRun() { ++InitFunctionRuns; }
static void countDeInitFunctionRun() { ++DeInitFunctionRuns; }

// Tests of the generic IR platform.
class LLJITPlatformTest : public testing::Test {
protected:
  void SetUp() override {
    InitializeNativeTarget();
    InitializeNativeTargetAsmPrinter();

    auto JOrErr =
        LLJITBuilder().setPlatformSetUp(setUpGenericLLVMIRPlatform).create();
    if (!JOrErr) {
      consumeError(JOrErr.takeError());
      GTEST_SKIP() << "Could not create an LLJIT for the host";
    }
    J = std::move(*JOrErr);

    // A bare JITDylib has no standard library module for the platform to
    // compile, so a test that defines only absolute symbols runs no JIT'd code.
    JD = &J->getExecutionSession().createBareJITDylib("bare");

    InitFunctionRuns = 0;
    DeInitFunctionRuns = 0;
  }

  // Define an init function and a deinit function under the names that the
  // platform recognizes. Absolute symbols stand in for an object file that
  // carries such functions.
  Error defineInitAndDeInitFunctions(ResourceTrackerSP RT, StringRef Id) {
    auto Flags = JITSymbolFlags::Exported | JITSymbolFlags::Callable;
    SymbolMap Functions;
    Functions[J->mangleAndIntern(("__orc_init_func." + Id).str())] = {
        ExecutorAddr::fromPtr(&countInitFunctionRun), Flags};
    Functions[J->mangleAndIntern(("__orc_deinit_func." + Id).str())] = {
        ExecutorAddr::fromPtr(&countDeInitFunctionRun), Flags};
    return JD->define(absoluteSymbols(std::move(Functions)), std::move(RT));
  }

  // Define an init function whose unit fails to materialize.
  Error defineFailingInitFunction(ResourceTrackerSP RT, StringRef Id) {
    SymbolFlagsMap Functions;
    Functions[J->mangleAndIntern(("__orc_init_func." + Id).str())] =
        JITSymbolFlags::Exported | JITSymbolFlags::Callable;
    return JD->define(std::make_unique<SimpleMaterializationUnit>(
                          std::move(Functions),
                          [](std::unique_ptr<MaterializationResponsibility> R) {
                            R->failMaterialization();
                          }),
                      std::move(RT));
  }

  std::unique_ptr<LLJIT> J;
  JITDylib *JD = nullptr;
};

// A unit that is removed takes its init and deinit functions with it. The
// platform skips their names.
TEST_F(LLJITPlatformTest, InitializeAfterRemovingUnit) {
  auto RT = JD->createResourceTracker();
  ASSERT_THAT_ERROR(defineInitAndDeInitFunctions(RT, "A"), Succeeded());
  ASSERT_THAT_ERROR(RT->remove(), Succeeded());

  EXPECT_THAT_ERROR(J->initialize(*JD), Succeeded());
  EXPECT_EQ(InitFunctionRuns, 0);
}

TEST_F(LLJITPlatformTest, DeinitializeAfterRemovingInitializedUnit) {
  auto RT = JD->createResourceTracker();
  ASSERT_THAT_ERROR(defineInitAndDeInitFunctions(RT, "A"), Succeeded());
  ASSERT_THAT_ERROR(J->initialize(*JD), Succeeded());
  ASSERT_THAT_ERROR(RT->remove(), Succeeded());

  EXPECT_THAT_ERROR(J->deinitialize(*JD), Succeeded());
  EXPECT_EQ(DeInitFunctionRuns, 0);
}

// A unit that fails to materialize fails the initialization of its JITDylib.
// Once the unit is removed, the functions registered beside it run.
TEST_F(LLJITPlatformTest, InitializeAfterRemovingFailedUnit) {
  ASSERT_THAT_ERROR(
      defineInitAndDeInitFunctions(JD->getDefaultResourceTracker(), "A"),
      Succeeded());
  auto RT = JD->createResourceTracker();
  ASSERT_THAT_ERROR(defineFailingInitFunction(RT, "B"), Succeeded());

  EXPECT_THAT_ERROR(J->initialize(*JD), Failed<FailedToMaterialize>());
  EXPECT_EQ(InitFunctionRuns, 0);

  ASSERT_THAT_ERROR(RT->remove(), Succeeded());
  EXPECT_THAT_ERROR(J->initialize(*JD), Succeeded());
  EXPECT_EQ(InitFunctionRuns, 1);
}

// A weak reference does not hide a function whose unit failed to materialize.
// The first call fails when it materializes the unit. The second call finds
// the function in the error state.
TEST_F(LLJITPlatformTest, InitializeFailsWhileFailedUnitRemains) {
  ASSERT_THAT_ERROR(
      defineFailingInitFunction(JD->getDefaultResourceTracker(), "A"),
      Succeeded());

  EXPECT_THAT_ERROR(J->initialize(*JD), Failed<FailedToMaterialize>());
  EXPECT_THAT_ERROR(J->initialize(*JD), Failed<FailedToMaterialize>());
}

} // namespace
