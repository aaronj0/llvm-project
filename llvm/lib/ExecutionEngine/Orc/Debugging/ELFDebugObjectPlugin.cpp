//===--------- ELFDebugObjectPlugin.cpp - JITLink debug objects -----------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "llvm/ExecutionEngine/Orc/Debugging/ELFDebugObjectPlugin.h"

#include "llvm/ADT/STLExtras.h"
#include "llvm/BinaryFormat/ELF.h"
#include "llvm/ExecutionEngine/JITLink/ELF.h"
#include "llvm/ExecutionEngine/Orc/Debugging/DebugInfoSupport.h"
#include "llvm/ExecutionEngine/Orc/LookupAndApply.h"
#include "llvm/ExecutionEngine/Orc/Shared/OrcRTBridge.h"
#include "llvm/Object/ELF.h"
#include "llvm/Support/Debug.h"
#include "llvm/Support/FormatVariadic.h"

#define DEBUG_TYPE "orc"

using namespace llvm::jitlink;
using namespace llvm::object;

namespace llvm {
namespace orc {

static constexpr StringLiteral DebugObjectSectionName =
    "__jitlink_elf_debug_object";

/// Write the addresses of the LinkGraph's sections into the section headers of
/// the debug object.
template <typename ELFT>
static Error patchSectionLoadAddresses(LinkGraph &G,
                                       MutableArrayRef<char> DebugObj) {
  auto Obj = ELFFile<ELFT>::create(StringRef(DebugObj.data(), DebugObj.size()));
  if (!Obj)
    return Obj.takeError();

  auto Headers = Obj->sections();
  if (!Headers)
    return Headers.takeError();

  LLVM_DEBUG(dbgs() << "Section load-addresses in debug object for \""
                    << G.getName() << "\":\n");
  for (const typename ELFT::Shdr &Header : *Headers) {
    auto Name = Obj->getSectionName(Header);
    if (!Name)
      return Name.takeError();
    // The section may have been merged into a different one during linking.
    Section *Sec = Name->empty() ? nullptr : G.findSectionByName(*Name);
    if (!Sec)
      continue;
    ExecutorAddr Addr = SectionRange(*Sec).getStart();
    if (!Addr)
      continue;
    const_cast<typename ELFT::Shdr &>(Header).sh_addr =
        static_cast<typename ELFT::uint>(Addr.getValue());
    LLVM_DEBUG(dbgs() << formatv("  {0:x16} {1}\n", Addr.getValue(), *Name));
  }
  return Error::success();
}

static Error patchSectionLoadAddresses(LinkGraph &G,
                                       MutableArrayRef<char> DebugObj) {
  auto [Class, Endian] =
      getElfArchType(StringRef(DebugObj.data(), DebugObj.size()));
  bool IsLE = Endian == ELF::ELFDATA2LSB;
  if (Class == ELF::ELFCLASS64)
    return IsLE ? patchSectionLoadAddresses<ELF64LE>(G, DebugObj)
                : patchSectionLoadAddresses<ELF64BE>(G, DebugObj);
  return IsLE ? patchSectionLoadAddresses<ELF32LE>(G, DebugObj)
              : patchSectionLoadAddresses<ELF32BE>(G, DebugObj);
}

ELFDebugObjectPlugin::ELFDebugObjectPlugin(ExecutionSession &ES,
                                           bool RequireDebugSections,
                                           Error &Err)
    : RequireDebugSections(RequireDebugSections) {
  // Pass bootstrap symbol for registration function to enable debugging
  ErrorAsOutParameter _(&Err);
  Err = lookupAndApply(ES.getBootstrapJITDylib(),
                       {recordAddr(rt::RegisterJITLoaderGDBAllocActionName,
                                   &RegistrationAction)});
}

void ELFDebugObjectPlugin::modifyPassConfig(MaterializationResponsibility &MR,
                                            LinkGraph &G,
                                            PassConfiguration &PassConfig) {
  // Graphs that were not created from an ELF object have no debug object.
  Section *OrigObj = G.findSectionByName(ELFOriginalObjectSectionName);
  if (!OrigObj || OrigObj->blocks_size() != 1)
    return;

  if (RequireDebugSections && none_of(G.sections(), [](Section &Sec) {
        return isDwarfSection(Sec.getName());
      })) {
    LLVM_DEBUG(dbgs() << "Skipping debug registration for LinkGraph '"
                      << G.getName() << "': no debug info\n");
    return;
  }

  // Step 1: Add the debug object to the graph. The memory manager copies it
  // into working memory together with the graph's other blocks.
  ArrayRef<char> Content = (*OrigObj->blocks().begin())->getContent();
  PassConfig.PostPrunePasses.push_back([Content](LinkGraph &G) {
    // There is nothing to debug if all code and data was pruned.
    if (all_of(G.sections(), [](Section &Sec) {
          return Sec.empty() || Sec.getMemLifetime() == MemLifetime::NoAlloc;
        }))
      return Error::success();
    auto &Sec = G.createSection(DebugObjectSectionName, MemProt::Read);
    G.createContentBlock(Sec, Content, ExecutorAddr(), G.getPointerSize(), 0);
    return Error::success();
  });

  // Step 2: Once the sections have addresses, patch them into the debug object
  // and register it when the graph's allocation is finalized.
  PassConfig.PostAllocationPasses.push_back([this](LinkGraph &G) -> Error {
    Section *Sec = G.findSectionByName(DebugObjectSectionName);
    if (!Sec)
      return Error::success();
    Block &B = **Sec->blocks().begin();
    if (Error Err = patchSectionLoadAddresses(G, B.getAlreadyMutableContent()))
      return Err;

    using namespace shared;
    G.allocActions().push_back(
        {cantFail(WrapperFunctionCall::Create<SPSArgList<SPSExecutorAddrRange>>(
             RegistrationAction, B.getRange())),
         {/* no deregistration */}});
    return Error::success();
  });
}

} // namespace orc
} // namespace llvm
