// Traffic light cycling Green → Yellow → Red → Green.
//
// Demonstrates the S()/T() forward-declaration macros, which let Root<> and
// Transitions<> appear before the struct definitions. This is useful when the
// wiring declarations benefit from being grouped at the top of the file and
// the state/transition implementations below.

#include "hfsm.h"
#include <iostream>
#include "tools/hfsm_generator.h"
#include "tools/hfsm_annotations.h"
using namespace hfsm;

#define S(name) struct name
#define T(name) struct name

enum class Signal { TICK };
using M = Machine<int&, Signal>;

S(RootState); S(Green); S(Yellow); S(Red);
T(Advance);

using States = M::Root<Composite<S(RootState), S(Green), S(Yellow), S(Red)>>;
using Transitions = M::Transitions<
    M::Transition<Green,  Yellow, Signal::TICK, T(AdvanceToYellow)>,
    M::Transition<Yellow, Red,    Signal::TICK, T(AdvanceToRed)>,
    M::Transition<Red,    Green,  Signal::TICK, T(AdvanceToGreen)>
>;
using FSM = M::Tcontroller<States, Transitions>;

struct RootState {};
struct Green  { static void on_enter(int&) { std::cout << "Green\n";  } };
struct Yellow { static void on_enter(int&) { std::cout << "Yellow\n"; } };
struct Red    { static void on_enter(int&) { std::cout << "Red\n";    } };
struct AdvanceToRed
{
    HFSM_ACTION("ActionToRed")
    static void on_action(int& ctx_);
    HFSM_GUARD("ToRedGuard")
    static bool on_guard(int& ctx_);
};
struct AdvanceToGreen
{
    HFSM_ACTION("ActionToGreen")
    static void on_action(int& ctx_);
    HFSM_GUARD("ToGreenGuard")
    static bool on_guard(int& ctx_);
};
struct AdvanceToYellow
{
    HFSM_ACTION("ActionToYellow")
    static void on_action(int& ctx_);
    HFSM_GUARD("ToYellowGuard")
    static bool on_guard(int& ctx_);
};

int main()
{
    std::cout << hfsm::generator::to_plantuml<States, Transitions>();
    return 0;
}