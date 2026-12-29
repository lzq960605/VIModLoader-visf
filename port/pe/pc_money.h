#pragma once
#include <stdint.h>

namespace vp {
namespace pe {

enum class PcCall : uint8_t {
    None, Hud, Bank, Stash, Cash, Total, Ready, CurrencyDef, ForEach, ItemLookup, EntityFromHandle, PedEntity, InventoryCash, Pay,
    NewTransaction, FindSlots, MakeChange, AddChange, FreeChange, Commit, Free, FindRemovals, Remove, Count,
    ScriptProgram = Count, Pin, Unpin,
    ScriptEnter, ScriptLeave, ScriptFind, PlayerRef,
    EntityObject, VehicleObject, PartsOf, PartIn, PiecesOf, TakeOff, TakeOffItem, PieceKeyOf, PieceReady, PieceLoad,
    OutfitNew, OutfitTie, OutfitFill, OutfitBuild, OutfitBuilt, OutfitFree, FitPart, PartSlots, SlotParts, ModelInfo, LookKey, LookFile, PutOn,
    WeaponOf,
    MenuLayout, MenuEvent, MenuButtons,
    BoneIndex, EvalPose, ParentOf, SkeletonOf, HandleOf,
    PedsNear
};
uint64_t pc_money_call(PcCall which);
uint64_t pc_money_player();
constexpr uint32_t kPcNoTransaction = 0xffffffffu;

}
}
