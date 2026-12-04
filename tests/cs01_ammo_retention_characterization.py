#!/usr/bin/env python3
"""Characterization only: exact d4652b55 ammo usage method and modeled sale tail.
Run from the repository root: python3 tests/cs01_ammo_retention_characterization.py
Requires GCC, Clang and UBSan. No server, database, network or persistent output.
The method is compiled with mock Player/Item dependencies. The selected-ID
reset is modeled separately, not an execution of native Core Spell::CheckItems.
The disposition tail is a model conditioned on earlier usage checks returning NONE.
It is not an actual sale, destroy, purchase, strategy or inventory execution.
A changed source hash intentionally refuses: review the new method first.
"""
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "src/Ai/Base/Value/ItemUsageValue.cpp"
SIGNATURE = "ItemUsage ItemUsageValue::QueryItemUsageForAmmo("
EXPECTED_LENGTH = 2368
EXPECTED_FNV32 = 0xa9e49f78

HARNESS = r'''#include <cstdint>
#include <cstdlib>
#include <iostream>
using uint32=std::uint32_t;
enum ItemUsage {ITEM_USAGE_NONE,ITEM_USAGE_EQUIP,ITEM_USAGE_AMMO,ITEM_USAGE_KEEP,ITEM_USAGE_VENDOR,ITEM_USAGE_AH};
constexpr int CLASS_HUNTER=3, CLASS_ROGUE=4, CLASS_WARRIOR=1;
constexpr int ITEM_SUBCLASS_WEAPON_GUN=3, ITEM_SUBCLASS_WEAPON_BOW=2, ITEM_SUBCLASS_WEAPON_CROSSBOW=18;
constexpr int ITEM_SUBCLASS_BULLET=3,ITEM_SUBCLASS_ARROW=2;
constexpr int INVENTORY_SLOT_BAG_0=0,EQUIPMENT_SLOT_RANGED=0,PLAYER_AMMO_ID=0;
struct DamageValues {float DamageMin,DamageMax;};
struct ItemTemplate {uint32 SubClass;DamageValues Damage[1];};
struct Item {ItemTemplate const* p; ItemTemplate const* GetTemplate() const{return p;}};
struct Bot {int cls=CLASS_HUNTER;Item* ranged=nullptr;uint32 selected=1;int getClass() const{return cls;} Item* GetItemByPos(int,int){return ranged;} uint32 GetUInt32Value(int) const{return selected;}};
struct Mgr {ItemTemplate const* p;ItemTemplate const* GetItemTemplate(uint32 id){return id==1?p:nullptr;}};
Mgr* sObjectMgr;
struct ItemUsageValue {Bot* bot;float better,current;float BetterStacks(ItemTemplate const*,char const*){return better;}float CurrentStacks(ItemTemplate const*){return current;}ItemUsage QueryItemUsageForAmmo(ItemTemplate const*);};
#include "policy.inc"
// Model the ordinary disposition tail only after earlier usage checks return NONE.
ItemUsage disposition(ItemUsage previous,bool sellPrice,bool quality,bool soulbound,bool bop){
  if(previous!=ITEM_USAGE_NONE)return previous;
  if(sellPrice){if(quality&&!soulbound&&!bop)return ITEM_USAGE_AH;else return ITEM_USAGE_VENDOR;}
  return ITEM_USAGE_NONE;
}
int main(){unsigned count=0, risk=0, rejected=0, allowed=0;auto check=[&](bool x){++count;if(!x)std::abort();};
for(uint32 weapon:{2u,3u,18u})for(int cls:{CLASS_HUNTER,CLASS_ROGUE,CLASS_WARRIOR})for(uint32 selected:{0u,1u})for(unsigned higher:{0u,1u})for(unsigned matching:{0u,1u})for(unsigned stock:{0u,1u,600u})for(unsigned better:{0u,1u,8u,11u})for(unsigned own:{0u,1u,8u,11u}){
  uint32 wanted=weapon==3?3u:2u;ItemTemplate wt{weapon,{{0,0}}},premium{wanted,{{10,10}}},candidate{matching?wanted:(wanted==2?3u:2u),{{higher?12.f:5.f,higher?12.f:5.f}}};Item ranged{&wt};Bot b{cls,&ranged,selected};Mgr m{&premium};sObjectMgr=&m;ItemUsageValue v{&b,float(better),float(own)};auto got=v.QueryItemUsageForAmmo(&candidate);
  if(!matching){check(got==ITEM_USAGE_NONE);}else if(!selected||higher){check(got==ITEM_USAGE_EQUIP);if(!selected&&!higher)++allowed;}else{check(got==ITEM_USAGE_NONE);++rejected;}
  if(selected&&stock==0){b.selected=0;check(v.QueryItemUsageForAmmo(&candidate)==(matching?ITEM_USAGE_EQUIP:ITEM_USAGE_NONE));}
  for(bool sellPrice:{false,true})for(bool quality:{false,true})for(bool soulbound:{false,true})for(bool bop:{false,true}){
    auto usage=disposition(got,sellPrice,quality,soulbound,bop);
    bool vendor=usage==ITEM_USAGE_AH||usage==ITEM_USAGE_VENDOR;
    check(vendor==(got==ITEM_USAGE_NONE&&sellPrice));
    check((usage==ITEM_USAGE_NONE)==(got==ITEM_USAGE_NONE&&!sellPrice));
    if(cls==CLASS_HUNTER&&matching&&selected&&!higher&&stock>0){check(got==ITEM_USAGE_NONE);if(vendor)++risk;}
  }
}
std::cout<<count<<" checks; "<<rejected<<" lower-DPS selected-ID refusals; "<<allowed<<" cleared-ID accepts; "<<risk<<" conditional sale classifications for stocked Hunter premium + lower-DPS backup\n";
}
'''

def main():
    source = SOURCE.read_text(encoding="utf-8")
    start = source.index(SIGNATURE)
    end = source.index("\n}\n", start) + 2
    policy = source[start:end].encode("utf-8")
    fingerprint = 2166136261
    for byte in policy:
        fingerprint = ((fingerprint ^ byte) * 16777619) & 0xffffffff
    if len(policy) != EXPECTED_LENGTH or fingerprint != EXPECTED_FNV32:
        raise SystemExit("Pinned source mismatch: review before running")
    with tempfile.TemporaryDirectory(prefix="cs01-ammo-") as scratch:
        folder = Path(scratch)
        (folder / "policy.inc").write_bytes(policy + b"\n")
        (folder / "test.cpp").write_text(HARNESS, encoding="utf-8")
        for compiler in ("g++", "clang++"):
            for standard in ("c++17", "c++20"):
                print(f"{compiler} {standard}", flush=True)
                subprocess.run([compiler, "-std=" + standard, "-O1", "-Wall", "-Wextra", "-Werror", "-pedantic", "-fsanitize=undefined", "-fno-sanitize-recover=all", "test.cpp", "-o", "test"], cwd=folder, check=True)
                subprocess.run([str(folder / "test")], cwd=folder, check=True)

if __name__ == "__main__":
    main()
