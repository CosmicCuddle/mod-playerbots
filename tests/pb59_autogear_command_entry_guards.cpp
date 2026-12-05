#include "AutoGearArgumentPolicy.h"
#include <iostream>
#include <string>
#include <cstdlib>

unsigned reached = 0, feedback = 0, checks = 0;
struct Player { bool IsInWorld() const { return true; } Player* GetSession() { return this; } std::string GetName() const { return "sender"; } };
struct PlayerbotAI { void TellError(char const*) { ++feedback; } void Whisper(char const*, std::string const&) { ++feedback; } };
struct Event { std::string param; std::string getParam() const { return param; } };
struct Config { bool AutoGearIPCapEnable = true; } sPlayerbotAIConfig;
struct AutoGearAction { PlayerbotAI* botAI; bool Execute(Event); };
struct BisGearAction { PlayerbotAI* botAI; bool Execute(Event); };

bool AutoGearAction::Execute(Event event)
{
    if (!PlayerbotsAutoGearSelection::AllowsAutoGearCommandArgument(event.getParam(), false))
    {
        botAI->TellError("Manual AutoGear item levels are disabled. Use autogear or autogear bis.");
        return false;
    }
    ++reached; return true;
}
bool BisGearAction::Execute(Event event)
{
    if (!PlayerbotsAutoGearSelection::AllowsAutoGearCommandArgument(event.getParam(), true))
    {
        botAI->TellError("Use autogear bis without an item level.");
        return false;
    }
    ++reached; return true;
}
bool RunPB59AutoGearWorldPlan(Player* bot, PlayerbotAI* ai, Player* sender, std::string_view argument, bool bis)
{
    if (!sPlayerbotAIConfig.AutoGearIPCapEnable || !bot || !ai || !sender ||
        !bot->IsInWorld() || !sender->IsInWorld() || !bot->GetSession() || !sender->GetSession())
        return false;
    if (!PlayerbotsAutoGearSelection::AllowsAutoGearCommandArgument(argument, bis))
    {
        ai->Whisper("Manual AutoGear item levels are disabled. Use autogear or autogear bis.", sender->GetName());
        return false;
    }
    ++reached; return true;
}

int main()
{
    Player bot, sender; PlayerbotAI ai;
    AutoGearAction normal{&ai}; BisGearAction bis{&ai};
    auto check = [&](bool value) { ++checks; if (!value) { std::cerr << "failed check " << checks << '\n'; std::exit(1); } };
    for (bool enabled : {false, true})
    {
        sPlayerbotAIConfig.AutoGearIPCapEnable = enabled;
        for (auto const* arg : {"0", "1", "66", "200", "65535", "4294967296", "+80", "-80", " 080 ", "reset 80", "RESET\t80", "8x", "8.0", "bis 80"})
        {
            reached = feedback = 0;
            check(!normal.Execute({arg})); check(!bis.Execute({arg}));
            check(!RunPB59AutoGearWorldPlan(&bot, &ai, &sender, arg, false));
            check(!RunPB59AutoGearWorldPlan(&bot, &ai, &sender, arg, true));
            check(reached == 0); check(feedback == (enabled ? 4u : 2u));
        }
        for (auto const* arg : {"", " ", "match", "green", "reset", "reset green"})
        {
            reached = 0; check(normal.Execute({arg})); check(reached == 1);
            check(RunPB59AutoGearWorldPlan(&bot, &ai, &sender, arg, false) == enabled);
            check(reached == (enabled ? 2u : 1u));
        }
        reached = 0; check(bis.Execute({""})); check(reached == 1);
        check(RunPB59AutoGearWorldPlan(&bot, &ai, &sender, "", true) == enabled);
        check(reached == (enabled ? 2u : 1u));
    }
    std::cout << checks << " entry guard checks passed\n";
}
