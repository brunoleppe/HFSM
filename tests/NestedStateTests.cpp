#include <gtest/gtest.h>
#include <vector>
#include <string>
#include "hfsm.h"

// ============================================================
// States declared *inside* the class that owns the machine.
//
// ============================================================

#define S(name) struct name
#define T(name) struct name

namespace
{
    enum class Ev { GO };

    // The state types are only forward-declared above the machine
    // member and defined further down in the class body.
    class DeviceForwardDeclared
    {
    public:
        DeviceForwardDeclared() : fsm(*this) {}

        void tick() { fsm.update(); }
        void go() { fsm.on_event(Ev::GO); }
        const std::vector<std::string>& log() const { return entries; }

    private:
        std::vector<std::string> entries;

        using M = hfsm::Machine<DeviceForwardDeclared&, Ev>;

        struct Off;
        struct On;
        struct Act;

        using States = M::Root<Off, On>;
        using Transitions = M::Transitions<
            M::Transition<Off, On, Ev::GO, Act>,
            M::Transition<On, Off, Ev::GO, Act>
        >;
        using FSM = M::Tcontroller<States, Transitions>;

        FSM fsm;

        struct Off
        {
            static void on_enter(DeviceForwardDeclared& d) { d.entries.emplace_back("Off"); }
            static void on_update(DeviceForwardDeclared& d) { d.entries.emplace_back("Off/update"); }

        };
        struct On
        {
            static void on_enter(DeviceForwardDeclared& d) { d.entries.emplace_back("On"); }
            static void on_update(DeviceForwardDeclared& d) { d.entries.emplace_back("On/update"); }

        };
        struct Act { static void on_action(DeviceForwardDeclared& d) { d.entries.emplace_back("act"); } };
    };

    // Nested states defined before the machine member, but the
    // enclosing class (and therefore the context type) is still incomplete.
    class DeviceInline
    {
    public:
        DeviceInline() : fsm(*this) {}

        void tick() { fsm.update(); }
        void go() { fsm.on_event(Ev::GO); }
        const std::vector<std::string>& log() const { return entries; }

    private:
        std::vector<std::string> entries;

        using M = hfsm::Machine<DeviceInline&, Ev>;

        struct RootS {};
        struct Off { static void on_enter(DeviceInline& d) { d.entries.emplace_back("Off"); } };
        struct On { static void on_enter(DeviceInline& d) { d.entries.emplace_back("On"); } };
        struct Act { static void on_action(DeviceInline& d) { d.entries.emplace_back("act"); } };

        using States = M::Root<hfsm::Composite<RootS, Off, On>>;
        using Transitions = M::Transitions<
            M::Transition<Off, On, Ev::GO, Act>,
            M::Transition<On, Off, Ev::GO, Act>
        >;
        using FSM = M::Tcontroller<States, Transitions>;

        FSM fsm;
    };
} // namespace

TEST(NestedStates, ForwardDeclaredNestedStatesRunTheirHandlers)
{
    DeviceForwardDeclared d;
    d.tick();
    d.go();
    d.tick();
    EXPECT_EQ(d.log(), (std::vector<std::string>{"Off", "Off/update","act", "On", "On/update"}));
}

TEST(NestedStates, InlineNestedStatesRunTheirHandlers)
{
    DeviceInline d;
    d.tick();
    d.go();
    d.tick();
    EXPECT_EQ(d.log(), (std::vector<std::string>{"Off", "act", "On"}));
}
