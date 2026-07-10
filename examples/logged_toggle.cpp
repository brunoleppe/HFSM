// Same Off <-> On toggle as toggle.cpp, but logged with zero changes to the
// state/transition code: swap M::Tcontroller for hfsm::log::Controller and carry
// a sink in the Context. Every enter/exit/action is traced automatically.

#include "hfsm.h"
#include "tools/hfsm_logger.h"
#include <iostream>

#include "tools/hfsm_generator.h"
#include "tools/hfsm_structure.h"

enum class Events { POWER };

struct stream_logger
{

    void on_enter(std::string_view s)  { std::cout << "-> enter  " << s << '\n'; }
    void on_exit(std::string_view s)   { std::cout << "<- exit   " << s << '\n'; }
    void on_action(std::string_view s) { std::cout << " / action " << s << '\n'; }

};

struct AppCtx
{
    stream_logger logger; // sink carried in the context (located at ctx.logger by default)
    bool powered = false;
};
using M = hfsm::Machine<AppCtx&, Events>;

struct RootState {};

struct Off
{
    static void on_enter(AppCtx& ctx) { ctx.powered = false; }
};

struct On
{
    static void on_enter(AppCtx& ctx) { ctx.powered = true; }
};

struct Toggle
{
    static void on_action(AppCtx&) {}
};

using States = M::Root<hfsm::Composite<RootState, Off, On>>;
using Transitions = M::Transitions<
    M::Transition<Off, On,  Events::POWER, Toggle>,
    M::Transition<On,  Off, Events::POWER, Toggle>
>;

using FSM = hfsm::log::Controller<AppCtx&, Events, States, Transitions>;

int main()
{

    hfsm::structure::validate<FSM>();
    const std::string puml = hfsm::generator::to_plantuml<States, Transitions>();
    std::cout << puml << std::endl;

    AppCtx ctx{};
    FSM machine{ctx};

    machine.update();                 // enters RootState -> Off
    machine.on_event(Events::POWER);
    machine.update();                 // exit Off, action, enter On
    machine.on_event(Events::POWER);
    machine.update();                 // exit On, action, enter Off
}
