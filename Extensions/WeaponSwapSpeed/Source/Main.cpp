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

#include "WeaponSwapSpeed.h"

// Define plugin
CLASSICSPATCH_DEFINE_PLUGIN(k_EPluginFlagGame, MakeVersion(1, 0, 0),
  "adhdandy", "Weapon Swap Speed", "Scales weapon raise/lower animation speed with wpn_fSwitchSpeed.");

#if _PATCHCONFIG_ENGINEPATCHES && SE1_VER == SE1_107 && defined(NDEBUG)

// Trampoline variables (static storage duration, like the sound plugin's hooks)
void (CAnimObject::*pWS_PlayAnim)(INDEX, ULONG) = &CAnimObject::PlayAnim;

// P_PlayAnim - adjust the shared animation speed before the animation starts
void CAnimObjWSPatch::P_PlayAnim(INDEX iNew, ULONG ulFlags) {
  WSP_OnPlayAnim(this, iNew);
  (this->*pWS_PlayAnim)(iNew, ulFlags);
};

static void InstallHooks(void) {
  _pShell->DeclareSymbol("persistent user FLOAT wpn_fSwitchSpeed;", &_wpn_fSwitchSpeed);

  CreatePatch(pWS_PlayAnim, &CAnimObjWSPatch::P_PlayAnim, "CAnimObject::PlayAnim(...)");

  CPrintF("WSP: weapon swap speed ready - use wpn_fSwitchSpeed 0.5..3.0\n");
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

// Module cleanup (function patches are destroyed automatically by the plugin)
CLASSICSPATCH_PLUGIN_SHUTDOWN(HIniConfig props)
{
};
