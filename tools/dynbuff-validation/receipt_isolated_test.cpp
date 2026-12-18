#include "SpellCastRetirementReceipt.h"
#include <cassert>
#include <array>
#include <thread>
// Test-only friends; these are NOT the native Spell or WorldObject classes.
class WorldObject { public: static bool Claim(SpellCastRetirementReceipt& r) { return r.TryClaim(); } static void Reject(SpellCastRetirementReceipt& r) { r.MarkRejected(); } };
class Spell { public: static void Retire(SpellCastRetirementReceipt& r) { r.MarkRetired(); } };
int main() {
 using R=SpellCastRetirementReceipt; using S=R::State;
 R a; assert(a.Read()==S::Fresh && !a.IsTerminal());
 WorldObject::Reject(a); Spell::Retire(a); assert(a.Read()==S::Fresh);
 assert(WorldObject::Claim(a)); assert(a.Read()==S::Pending && !a.IsTerminal());
 assert(!WorldObject::Claim(a)); WorldObject::Reject(a);
 assert(a.Read()==S::Rejected && a.IsTerminal()); Spell::Retire(a);
 assert(a.Read()==S::Rejected && !WorldObject::Claim(a));
 R b; assert(WorldObject::Claim(b)); Spell::Retire(b);
 assert(b.Read()==S::Retired && b.IsTerminal()); WorldObject::Reject(b);
 assert(b.Read()==S::Retired && !WorldObject::Claim(b));
 for(int i=0;i<100;i++) {
  R r; std::atomic<int> winners{0}; std::atomic<bool> start{false}; std::array<std::thread,8> workers;
  for(auto& t:workers) t=std::thread([&]{while(!start.load(std::memory_order_acquire)) std::this_thread::yield(); if(WorldObject::Claim(r)) winners.fetch_add(1);});
  start.store(true,std::memory_order_release); for(auto& t:workers)t.join();
  assert(winners.load()==1 && r.Read()==S::Pending);
  std::thread x([&]{WorldObject::Reject(r);}), y([&]{Spell::Retire(r);}); x.join(); y.join();
  auto terminal=r.Read(); assert(r.IsTerminal()); WorldObject::Reject(r); Spell::Retire(r);
  assert(r.Read()==terminal && !WorldObject::Claim(r));
 }
}
