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

#include <GameV/SessionProperties.h>

#include <vector>

#if _PATCHCONFIG_ENGINEPATCHES && SE1_VER == SE1_107 && defined(NDEBUG)

// Same cvar as the entity-side version, so an existing PersistentSymbols value carries over.
FLOAT _wpn_fSwitchSpeed = 1.0f;

// Model animations hold their speed in the shared CAnimData, so the base speed must be
// remembered before the first write. Keyed by data + animation, with the name as a guard
// against a reloaded model data reusing the same address.
struct WSPBaseSpeed {
  CAnimData *pad;
  INDEX iAnim;
  CTString strName;
  TIME tmBase;
};

static std::vector<WSPBaseSpeed> _aWSBases;

static BOOL WSP_IsSwitchAnim(const CAnimInfo &ai) {
  return _stricmp(ai.ai_AnimName, "Activate") == 0
      || _stricmp(ai.ai_AnimName, "Deactivate") == 0;
};

// 1.0 outside single player, clamped cvar inside (same limits as the entity version)
static FLOAT WSP_GetFactor(void) {
  if (_pNetwork == NULL) return 1.0f;

  const CSessionProperties *psp = (const CSessionProperties *)_pNetwork->GetSessionProperties();
  if (psp == NULL || !psp->sp_bSinglePlayer) return 1.0f;

  const FLOAT fSpeed = _wpn_fSwitchSpeed;
  if (fSpeed < 0.5f) return 0.5f;
  if (fSpeed > 3.0f) return 3.0f;
  return fSpeed;
};

static TIME WSP_GetBaseSpeed(CAnimData *pad, INDEX iAnim, const CAnimInfo &ai) {
  for (INDEX i = 0; i < (INDEX)_aWSBases.size(); i++) {
    WSPBaseSpeed &bs = _aWSBases[i];

    if (bs.pad == pad && bs.iAnim == iAnim) {
      // Reloaded model data at the same address: start the base over from the file value
      if (bs.strName != ai.ai_AnimName) bs.tmBase = ai.ai_SecsPerFrame;

      bs.strName = ai.ai_AnimName;
      return bs.tmBase;
    }
  }

  WSPBaseSpeed bs;
  bs.pad = pad;
  bs.iAnim = iAnim;
  bs.strName = ai.ai_AnimName;
  bs.tmBase = ai.ai_SecsPerFrame;
  _aWSBases.push_back(bs);
  return bs.tmBase;
};

// Runs before the original PlayAnim, so the animation length (and any autowait on it)
// already reflects the scaled speed. Applies to every model with Activate/Deactivate
// animations, which in practice means weapon models, including custom replacements.
void WSP_OnPlayAnim(CAnimObject *pao, INDEX iAnim) {
  CAnimData *pad = pao->GetData();
  if (pad == NULL) return;

  CAnimInfo ai;
  pad->GetAnimInfo(iAnim, ai);

  if (!WSP_IsSwitchAnim(ai)) return;

  const TIME tmBase = WSP_GetBaseSpeed(pad, iAnim, ai);
  pad->SetSpeed(iAnim, tmBase / WSP_GetFactor());
};

#endif // _PATCHCONFIG_ENGINEPATCHES && SE1_VER == SE1_107 && defined(NDEBUG)
