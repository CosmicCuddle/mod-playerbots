#!/usr/bin/env python3
"""Focused FAP Package C test; extracts production snippets, uses mocked native types.
Does not compile, start, or modify a worldserver. Supply the matching candidate trees.
"""
import argparse
from pathlib import Path
import subprocess
import tempfile

HARNESS = r'''
#include "FeralWeaponScalingRefreshPolicy.h"
#include <cstdlib>
#include <iostream>
#include <limits>
namespace Fap = NaxxramasFeralWeaponScaling;
using uint32 = std::uint32_t;
using int32 = std::int32_t;
enum { CLASS_DRUID = 11, CLASS_CONTEXT_STATS = 0, DRUID_TAB_FERAL = 1,
       EQUIPMENT_SLOT_MAINHAND = 15, EQUIPMENT_SLOT_OFFHAND = 16,
       ITEM_CLASS_WEAPON = 2, ITEM_SUBCLASS_WEAPON_MACE = 4,
       ITEM_SUBCLASS_WEAPON_MACE2 = 5, ITEM_SUBCLASS_WEAPON_POLEARM = 6,
       ITEM_SUBCLASS_WEAPON_STAFF = 10, ITEM_SUBCLASS_WEAPON_FIST = 13,
       ITEM_SUBCLASS_WEAPON_DAGGER = 15, INVTYPE_WEAPON = 13,
       INVTYPE_2HWEAPON = 17, INVTYPE_WEAPONMAINHAND = 21,
       STATS_TYPE_ATTACK_POWER = 0 };
enum CollectorType { MELEE_DMG = 1, MELEE_TANK = 2, MELEE = 3, SPELL_DMG = 8, SPELL_HEAL = 16 };
struct ItemTemplate {
    int ScalingStatDistribution = 0, ScalingStatValue = 0, Class = ITEM_CLASS_WEAPON;
    int SubClass = ITEM_SUBCLASS_WEAPON_STAFF, InventoryType = INVTYPE_2HWEAPON;
    float dps = 29.0f;
    float getDPS() const { return dps; }
};
struct Player {
    int cls = CLASS_DRUID;
    std::optional<unsigned> stage = 7;
    int limit = 0, form = 0;
    float equippedDps = 5.0f;
    uint32 published = 17;
    bool IsClass(int c, int) const { return cls == c; }
    uint32 CalculateAdditionalFeralWeaponAPForItem(ItemTemplate const*, int32);
};
struct Manager {
    Fap::Profiles profiles{0.5, 0.75, 1.0};
    bool active = true;
    unsigned calls = 0;
    void OnPlayerCalculateAdditionalFeralWeaponAP(Player* p, float dps, uint32& ap) {
        ++calls;
        if (active)
            ap = Fap::AdditionalFap(dps, Fap::CoefficientFor(profiles, Fap::ResolveLimitedEra(p->stage, p->limit)));
    }
};
Manager mgr;
Manager* sScriptMgr = &mgr;
#include "candidate.inc"
struct Collector { float stats[1]; };
float Score(Player* player_, ItemTemplate const* proto, int cls, int tab, CollectorType type_, int slot, float baseline) {
    Collector c{{baseline}};
    Collector* collector_ = &c;
#include "score.inc"
    return c.stats[0];
}
unsigned checks = 0;
void Check(bool ok, int line) {
    ++checks;
    if (!ok) { std::cerr << "Failed at " << line << '\n'; std::exit(1); }
}
#define CHECK(...) Check(static_cast<bool>((__VA_ARGS__)), __LINE__)
int main() {
    Player p;
    ItemTemplate item;
    for (int sub : {4, 5, 6, 10, 13, 15})
        for (int inv : {13, 17, 21}) {
            item.SubClass = sub; item.InventoryType = inv;
            CHECK(GetOrdinaryFeralWeaponDps(&item) == 29.0f);
            for (int form : {0, 1, 5, 8, 31}) {
                p.form = form;
                p.equippedDps = float(form + 1);
                for (auto type : {MELEE_DMG, MELEE_TANK, SPELL_DMG, SPELL_HEAL})
                    for (int tab : {0, 1, 2})
                        for (int slot : {-1, 15, 16, 17}) {
                            unsigned before = mgr.calls;
                            bool eligible = tab == 1 && (type & MELEE) && slot == 15;
                            float result = Score(&p, &item, p.cls, tab, type, slot, 37.0f);
                            CHECK(result == 37.0f + (eligible ? 203.0f : 0.0f));
                            CHECK(mgr.calls == before + (eligible ? 1u : 0u));
                            CHECK(p.published == 17 && p.equippedDps == float(form + 1) && p.form == form);
                        }
            }
        }
    item = {};
    CHECK(p.CalculateAdditionalFeralWeaponAPForItem(&item, 15) == 203);
    p.stage = 8; CHECK(p.CalculateAdditionalFeralWeaponAPForItem(&item, 15) == 304);
    p.stage = 12; CHECK(p.CalculateAdditionalFeralWeaponAPForItem(&item, 15) == 304);
    p.stage = 13; CHECK(p.CalculateAdditionalFeralWeaponAPForItem(&item, 15) == 406);
    p.limit = 7; CHECK(p.CalculateAdditionalFeralWeaponAPForItem(&item, 15) == 203);
    p.limit = 0; p.stage = std::nullopt;
    CHECK(p.CalculateAdditionalFeralWeaponAPForItem(&item, 15) == 0);
    p.stage = 7;
    item.dps = 95.2632f;
    CHECK(Score(&p, &item, 11, 1, MELEE_DMG, 15, 566.0f) == 949.0f);
    mgr.profiles[0] = 0.0;
    CHECK(Score(&p, &item, 11, 1, MELEE_DMG, 15, 566.0f) == 566.0f);
    mgr.profiles[0] = 0.5; mgr.active = false;
    CHECK(Score(&p, &item, 11, 1, MELEE_DMG, 15, 566.0f) == 566.0f);
    mgr.active = true;
    CHECK(p.CalculateAdditionalFeralWeaponAPForItem(nullptr, 15) == 0);
    item.ScalingStatDistribution = 1; CHECK(p.CalculateAdditionalFeralWeaponAPForItem(&item, 15) == 0);
    item.ScalingStatDistribution = 0; item.ScalingStatValue = 1; CHECK(p.CalculateAdditionalFeralWeaponAPForItem(&item, 15) == 0);
    item.ScalingStatValue = 0; item.Class = 4; CHECK(p.CalculateAdditionalFeralWeaponAPForItem(&item, 15) == 0);
    item.Class = 2; item.SubClass = 7; CHECK(p.CalculateAdditionalFeralWeaponAPForItem(&item, 15) == 0);
    item.SubClass = 10; item.InventoryType = 22; CHECK(p.CalculateAdditionalFeralWeaponAPForItem(&item, 15) == 0);
    item.InventoryType = 17; p.cls = 1; CHECK(p.CalculateAdditionalFeralWeaponAPForItem(&item, 15) == 0);
    CHECK(Score(&p, &item, 1, 1, MELEE_DMG, 15, 566.0f) == 566.0f);
    p.cls = 11;
    for (float invalid : {0.0f, -1.0f, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()}) {
        item.dps = invalid; CHECK(p.CalculateAdditionalFeralWeaponAPForItem(&item, 15) == 0);
    }
    std::cout << checks << " checks passed\n";
}
'''


def extract(path, start, end):
    source = path.read_text(encoding="utf-8")
    assert source.count(start) == 1, f"Unexpected source anchor in {path}"
    pos = source.index(start)
    return source[pos:source.index(end, pos)].rstrip()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--core", type=Path, required=True)
    parser.add_argument("--module", type=Path, required=True)
    parser.add_argument("--playerbots", type=Path, default=Path(__file__).resolve().parents[1])
    parser.add_argument("--cxx", default="g++")
    parser.add_argument("--sanitize", action="store_true")
    parser.add_argument("--opt", choices=["0", "2"], default="2")
    args = parser.parse_args()
    candidate = extract(args.core / "src/server/game/Entities/Player/Player.cpp",
                        "static float GetOrdinaryFeralWeaponDps(", "void Player::_ApplyItemBonuses(")
    score = extract(args.playerbots / "src/Mgr/Item/StatsWeightCalculator.cpp",
                    "    if (cls == CLASS_DRUID && tab == DRUID_TAB_FERAL && (type_ & CollectorType::MELEE) &&\n        slot == EQUIPMENT_SLOT_MAINHAND)",
                    "\n\n    if (randomPropertyIds != 0)")
    with tempfile.TemporaryDirectory(prefix="fap-candidate-") as temp:
        work = Path(temp)
        (work / "candidate.inc").write_text(candidate + "\n")
        (work / "score.inc").write_text(score + "\n")
        (work / "test.cpp").write_text(HARNESS)
        cmd = [args.cxx, "-std=c++17", "-O" + args.opt, "-Wall", "-Wextra", "-Wpedantic", "-Werror",
               "-I", str((args.module / "src/Systems").resolve()), str(work / "test.cpp"), "-o", str(work / "test")]
        if args.sanitize:
            cmd.extend(["-fsanitize=undefined,float-cast-overflow", "-fno-sanitize-recover=all"])
        subprocess.run(cmd, check=True)
        subprocess.run([str(work / "test")], check=True)


if __name__ == "__main__":
    main()
