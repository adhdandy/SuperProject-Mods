/* Copyright (c) 2022-2026 Dreamy Cecil
This program is free software; you can redistribute it and/or modify
it under the terms of version 2 of the GNU General Public License as published by
the Free Software Foundation


This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License along
with this program; if not, write to the Free Software Foundation, Inc.,
51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA. */

#include "StdH.h"

#include "SoundDS3D.h"

// Define extension
CLASSICSPATCH_DEFINE_EXTENSION("PATCH_EXT_soundds3d", k_EPluginFlagEngine | k_EPluginFlagGame, MakeVersion(1, 0, 0),
  "adhdandy", "DS3D Spatial Audio", "Per-sound DirectSound3D positional audio for Serious Sam Classics Patch.");

// Define handle to this extension, which is then accessible via EXTENSIONMODULE_LOCALHANDLE
CLASSICSPATCH_DEFINE_EXTENSION_HANDLE;

#if _PATCHCONFIG_ENGINEPATCHES && SE1_VER == SE1_107 && defined(NDEBUG)

// 06 s10.1/s10.3 - trampoline variables (static storage duration, AGENTS invariant 4;
// static-typed PMFs hold the concrete address on MSVC x86 - 06 s10.3). CreatePatch()
// below rewrites each variable to hold the trampoline; the dtor and MixSound addresses
// are filled at registration time.
void (CSoundObject::*pDS_Play_internal)(CSoundData *, SLONG) = &CSoundObject::Play_internal;
void (CSoundObject::*pDS_Stop_internal)(void) = &CSoundObject::Stop_internal;
void (CSoundObject::*pDS_dtor)(void) = NULL;                               // filled with the 0x7E150 export at registration
void (CSoundLibrary::*pDS_UpdateSounds)(void) = &CSoundLibrary::UpdateSounds;
CSoundLibrary::SoundFormat (CSoundLibrary::*pDS_SetFormat)(CSoundLibrary::SoundFormat, BOOL) = &CSoundLibrary::SetFormat;
void (CSoundLibrary::*pDS_Mute)(void) = &CSoundLibrary::Mute;
void (CSoundData::*pDS_ClearBuffer)(void) = &CSoundData::ClearBuffer;
void (*pDS_MixSound)(CSoundObject *) = NULL;                               // filled with the engine base + 0x7AF80 at registration

// P_MixSound (free function, SoundLibrary.h:47) - shadowed entries (table membership
// && bBypass) are skipped here (D1); everything else mixed by the stock mixer. Timer
// thread: one table lookup + a precomputed flag read, no cvars (08 s7)
void PDS_MixSound(CSoundObject *pso) {
  if (DS3D_IsShadowBypassed(pso)) return;

  pDS_MixSound(pso);
};

// P_Play_internal - registration happens BEFORE the original (Play holds sl_csSound,
// the first mix block can never see an unregistered playing sound - 07 s7.4);
// the inlined Stop_internal inside the original never passes through P_Stop_internal
// (05 s1.3), so the re-play stale-buffer release runs after it (08 s3 step 3)
void CSoundObjDSPatch::P_Play_internal(CSoundData *pCsdLink, SLONG slFlags) {
  DS3D_OnPlayPre(this, pCsdLink, slFlags);

  (this->*pDS_Play_internal)(pCsdLink, slFlags);

  DS3D_OnPlayPost(this);
};

// P_Stop_internal - explicit stops only; original first (it clears the engine state
// and releases the channel), then the shadow detaches: non-looping still-playing
// buffers go to the orphan list (99 #17 play-out), looping ones are force-released
// (07 s15)
void CSoundObjDSPatch::P_Stop_internal(void) {
  (this->*pDS_Stop_internal)();
  DS3D_OnStop(this);
};

// P_dtor - release the shadow BEFORE the original (its Stop_internal is inlined, so a
// destroyed shadowed object would otherwise dangle in the table)
void CSoundObjDSPatch::P_dtor(void) {
  DS3D_OnDtor(this);
  (this->*pDS_dtor)();
};

// P_UpdateSounds - spatial store for every shadowed sound first (same values and
// ordering as the engine's per-sound P_Update3DEffects pass), then the original, then
// the s4 driver tail
void CSoundLibDSPatch::P_UpdateSounds(void) {
  DS3D_StoreAllSpatial();

  (this->*pDS_UpdateSounds)();

  DS3D_DriverTail();
};

// P_SetFormat - pre: free templates + release ALL shadows via ReleaseForRecommit
// (entries kept); post: re-apply the beta listener params on the fresh device (the next
// P_UpdateSounds tail recommits at the synced offsets - RECREATE, 07 s13 item 15) or,
// when the listener is gone, DropToSoftware all + forced mode disable (08 s11 step 4)
CSoundLibrary::SoundFormat CSoundLibDSPatch::P_SetFormat(CSoundLibrary::SoundFormat EsfNew, BOOL bReload) {
  DS3D_OnSetFormatPre();
  CSoundLibrary::SoundFormat EsfRet = (this->*pDS_SetFormat)(EsfNew, bReload);
  DS3D_OnSetFormatPost();
  return EsfRet;
};

// P_Mute - original (zeroes mix buffers, sets _bMuted); then Stop every playing
// shadow + bGateStopped, buffers kept (07 sG7 companion - resume from the DS position)
void CSoundLibDSPatch::P_Mute(void) {
  (this->*pDS_Mute)();
  DS3D_OnMute();
};

// P_ClearBuffer - invalidate the cached template (07 sG1 single invalidation point)
void CSoundDataDSPatch::P_ClearBuffer(void) {
  (this->*pDS_ClearBuffer)();

  DS3D_OnClearBuffer(this);
};

// 08 s1 - per-sound DirectSound3D hooks (Steam TSE 1.07 release only). Registered from
// the plugin startup, so a partial install is always refused: shadows without the
// MixSound skip = double audio; skip without shadows = silent zombies.
static void InstallHooks(void) {
  CPrintF("DS3D: plugin loaded - installing TSE 1.07 sound hooks\n");

  SoundDS3D_Init(); // 08 s2 - declare the cvars once

  // P_Play_internal (08 s3) - trampoline stored in the static variable
  CreatePatch(pDS_Play_internal, &CSoundObjDSPatch::P_Play_internal, "CSoundObject::Play_internal(...)");

  // P_Stop_internal (08 s3) - prologue is not decodable past +4 (07 s13 item 9): 7-byte rewrite.
  // FuncPatch_ForceRewrite(7) applies to the NEXT CreatePatch and resets after it, so the two
  // lines MUST stay adjacent - never insert another CreatePatch call between them.
  FuncPatch_ForceRewrite(7);
  CreatePatch(pDS_Stop_internal, &CSoundObjDSPatch::P_Stop_internal, "CSoundObject::Stop_internal()");

  // P_dtor (08 s3) - exported 0x7E150, hooked by mangled name (&~CSoundObject is not formable)
  void *pvDtor = ClassicsCore_GetEngineSymbol("??1CSoundObject@@QAE@XZ");

  if (pvDtor != NULL) {
    *reinterpret_cast<void **>(&pDS_dtor) = pvDtor;
    CreatePatch(pDS_dtor, &CSoundObjDSPatch::P_dtor, "CSoundObject::~CSoundObject()");

  } else {
    _bDS3DHooksOk = FALSE; // 08 s6 - refuse the mode; step 3 gates registration on this
    CPrintF("DS3D: CSoundObject dtor not found - snd_bDS3DSpatial refused\n"); // 08 s3 refusal
  }

  // P_UpdateSounds / P_SetFormat / P_Mute / P_ClearBuffer (08 s3)
  CreatePatch(pDS_UpdateSounds, &CSoundLibDSPatch::P_UpdateSounds, "CSoundLibrary::UpdateSounds()");
  CreatePatch(pDS_SetFormat, &CSoundLibDSPatch::P_SetFormat, "CSoundLibrary::SetFormat(...)");
  CreatePatch(pDS_Mute, &CSoundLibDSPatch::P_Mute, "CSoundLibrary::Mute()");
  CreatePatch(pDS_ClearBuffer, &CSoundDataDSPatch::P_ClearBuffer, "CSoundData::ClearBuffer()");

  // P_MixSound (08 s3) - raw engine address; byte-compare + module identity BEFORE patching
  pDS_MixSound = (void (*)(CSoundObject *))((UBYTE *)ClassicsCore_GetEngineHandle() + 0x7AF80);

  if (SoundDS3D_CheckMixSound()) {
    CreatePatch(pDS_MixSound, &PDS_MixSound, "CSoundObject::MixSound(...)");

  } else {
    _bDS3DHooksOk = FALSE; // 08 s6 - refuse the mode; step 3 gates registration on this
    CPrintF("DS3D: MixSound prologue/module check failed - snd_bDS3DSpatial refused\n"); // invariant 3
  }

  if (_bDS3DHooksOk) {
    CPrintF("DS3D: plugin ready - use snd_bDS3DSpatial 1 to enable spatial audio\n");
  } else {
    CPrintF("DS3D: plugin loaded but hooks were refused - see messages above\n");
  }
};

#endif // _PATCHCONFIG_ENGINEPATCHES && SE1_VER == SE1_107 && defined(NDEBUG)

// Module entry point
CLASSICSPATCH_PLUGIN_STARTUP(HIniConfig props, PluginEvents_t &events)
{
#if _PATCHCONFIG_ENGINEPATCHES && SE1_VER == SE1_107 && defined(NDEBUG)
  if (!ClassicsCore_IsGameApp()) return;

  InstallHooks();
#endif
};

// Module cleanup (all function patches are destroyed automatically by the plugin)
CLASSICSPATCH_PLUGIN_SHUTDOWN(HIniConfig props)
{
};
