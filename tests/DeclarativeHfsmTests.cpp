#include <array>
#include <gtest/gtest.h>
#include <string>
#include <vector>
#include "hfsm.h"

// Composite / AutomaticTransition are at namespace scope; M::Transition and M::InternalTransition
// are nested inside Machine so the EventType NTTP is strongly typed.

#define S(name) struct name
#define T(name) struct name

struct log_ctx
{
    std::vector<std::string> events;
};

enum class Events
{
    EVT_TO_B = 1,
    EVT_PING = 2,
    EVT_SELF = 3,
    EVT_TO_C = 3,
};

using namespace hfsm;
using M = Machine<log_ctx&, Events>;

using States = M::Root<Composite<S(RootState), S(AState), S(BState), S(CState)>, // RootState's default child is AState
                                                                                 // (the First arg)
                       S(DState)>;

using Transitions =
    M::Transitions<M::Transition<AState, BState, Events::EVT_TO_B, T(RejectingTransition)>, // A's guard always fails ->
                                                                                            // falls through
                   M::Transition<RootState, BState, Events::EVT_TO_B, T(ToB)>, // ancestor fallback, fires instead
                   M::InternalTransition<AState, Events::EVT_PING, T(PingTransition)>,
                   M::Transition<BState, BState, Events::EVT_SELF, T(SelfTransition)>, // self-transition
                   M::Transition<AState, CState, Events::EVT_TO_C, T(ToC)>,
                   M::AutomaticTransition<CState, DState, T(ToD)>>;

struct RootState
{
    static void on_enter(log_ctx& ctx) { ctx.events.push_back("enter:Root"); }
    static void on_exit(log_ctx& ctx) { ctx.events.push_back("exit:Root"); }
};

struct AState
{
    static void on_enter(log_ctx& ctx) { ctx.events.push_back("enter:A"); }
    static void on_exit(log_ctx& ctx) { ctx.events.push_back("exit:A"); }
};

struct BState
{
    static void on_enter(log_ctx& ctx)  { ctx.events.push_back("enter:B"); }
    static void on_exit(log_ctx& ctx)  { ctx.events.push_back("exit:B"); }
};

struct CState
{
    static void on_enter(log_ctx& ctx)  { ctx.events.push_back("enter:C"); }
    static void on_exit(log_ctx& ctx)  { ctx.events.push_back("exit:C"); }
};

struct DState
{
    static void on_enter(log_ctx& ctx)  { ctx.events.push_back("enter:D"); }
    static void on_exit(log_ctx& ctx)  { ctx.events.push_back("exit:D"); }
};

struct RejectingTransition
{
    static bool on_guard(log_ctx& ctx)  { return false; }
    static void on_action(log_ctx& ctx)  { ctx.events.push_back("action:should-not-fire"); }
};

struct ToB
{
    static void on_action(log_ctx& ctx)  { ctx.events.push_back("action:to-B"); }
};
struct ToC
{
    static void on_action(log_ctx& ctx)  { ctx.events.push_back("action:to-C"); }
};
struct ToD
{
    static void on_action(log_ctx& ctx)  { ctx.events.push_back("action:to-D"); }
};


struct SelfTransition
{
    static void on_action(log_ctx& ctx)  { ctx.events.push_back("action:self"); }
};

struct PingTransition
{
    static void on_action(log_ctx& ctx)  { ctx.events.push_back("action:ping"); }
};


using FSM = M::Tcontroller<States, Transitions>;

static_assert(States::Size == 5);
static_assert(States::Depth == 2);
static_assert(States::parentTable() == std::array<int, 5>{-1, 0, 0, 0, -1});
static_assert(States::initialStateTable() == std::array<int, 5>{1, -1, -1, -1, -1});

class DeclarativeHfsmTest : public ::testing::Test
{
protected:
    log_ctx ctx;
    FSM machine{ctx};
};

TEST_F(DeclarativeHfsmTest, InitializeEntersRootThenDefaultChild)
{
    machine.update();
    EXPECT_EQ(ctx.events, (std::vector<std::string>{"enter:Root", "enter:A"}));
}

TEST_F(DeclarativeHfsmTest, InternalTransitionRunsOnlyAction)
{
    machine.update();
    ctx.events.clear();

    machine.on_event(Events::EVT_PING);
    machine.update();
    EXPECT_EQ(ctx.events, (std::vector<std::string>{"action:ping"}));
}

TEST_F(DeclarativeHfsmTest, RejectedGuardFallsThroughToAncestorRow)
{
    machine.update();
    ctx.events.clear();

    machine.on_event(Events::EVT_TO_B);
    machine.update();
    EXPECT_EQ(ctx.events, (std::vector<std::string>{"exit:A", "action:to-B", "enter:B"}));
}

TEST_F(DeclarativeHfsmTest, SelfTransitionForcesFullExitReEnter)
{
    machine.update();
    machine.on_event(Events::EVT_TO_B); // move to B first
    machine.update();
    ctx.events.clear();

    machine.on_event(Events::EVT_SELF);
    machine.update();
    EXPECT_EQ(ctx.events, (std::vector<std::string>{"exit:B", "action:self", "enter:B"}));
}

TEST_F(DeclarativeHfsmTest, NoMatchingRowIsANoOp)
{
    machine.update();
    machine.on_event(Events::EVT_TO_B); // move to B
    machine.update();
    ctx.events.clear();

    machine.on_event(Events::EVT_PING); // B has no PING row, neither does Root
    machine.update();
    EXPECT_TRUE(ctx.events.empty());
}

TEST_F(DeclarativeHfsmTest, AutomaticTransition)
{
    machine.update();
    ctx.events.clear();
    machine.on_event(Events::EVT_TO_C);
    machine.update();
    machine.update();
    EXPECT_EQ(ctx.events,
              (std::vector<std::string>{"exit:A", "action:to-C", "enter:C", "exit:C", "exit:Root", "action:to-D",
                                        "enter:D"}));
}
