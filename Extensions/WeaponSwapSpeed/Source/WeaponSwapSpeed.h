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

#ifndef CECIL_INCL_EXTENSIONS_WEAPONSWAPSPEED_H
#define CECIL_INCL_EXTENSIONS_WEAPONSWAPSPEED_H

#ifdef PRAGMA_ONCE
  #pragma once
#endif

#if _PATCHCONFIG_ENGINEPATCHES && SE1_VER == SE1_107 && defined(NDEBUG)

class CAnimObjWSPatch : public CAnimObject {
  public:
    void P_PlayAnim(INDEX iNew, ULONG ulFlags);
};

extern FLOAT _wpn_fSwitchSpeed;

void WSP_OnPlayAnim(CAnimObject *pao, INDEX iAnim);

#endif // _PATCHCONFIG_ENGINEPATCHES && SE1_VER == SE1_107 && defined(NDEBUG)

#endif // CECIL_INCL_EXTENSIONS_WEAPONSWAPSPEED_H
