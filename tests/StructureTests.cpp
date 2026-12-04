#include <array>
#include <gtest/gtest.h>
#include "hfsm.h"
#include "tools/hfsm_structure.h"

// ============================================================
// Compile-time unit tests for the detail helpers.
// Use plain row / auto_row values — no machine wiring needed.
// ============================================================

struct Ctx {};
using ctrl       = hfsm::controller<Ctx>;
using row        = hfsm::base_controller::base_row;
using auto_row   = hfsm::base_controller::base_auto_row;
using entry      = hfsm::csr::entry<row>;
using auto_entry = hfsm::csr::entry<auto_row>;

constexpr int kNoop = 0;

// --- no_duplicate_triggers ---

static_assert(hfsm::structure::detail::no_duplicate_triggers(
    hfsm::csr::build<2>(std::array<entry, 0>{})));

static_assert(hfsm::structure::detail::no_duplicate_triggers(
    hfsm::csr::build<2>(std::array{
        entry{0, row::make_normal(1, 1, kNoop)},
        entry{0, row::make_normal(1, 2, kNoop)}, // same from, different eventId
    })));

static_assert(!hfsm::structure::detail::no_duplicate_triggers(
    hfsm::csr::build<3>(std::array{
        entry{0, row::make_normal(1, 1, kNoop)},
        entry{0, row::make_normal(2, 1, kNoop)}, // same from + eventId, different to
    })));

static_assert(!hfsm::structure::detail::no_duplicate_triggers(
    hfsm::csr::build<3>(std::array{
        entry{0, row::make_normal(1, 5, kNoop)},
        entry{1, row::make_normal(2, 7, kNoop)},
        entry{0, row::make_normal(2, 5, kNoop)}, // duplicates row[0]
    })));

// --- no_auto_self_loops ---

static_assert(hfsm::structure::detail::no_auto_self_loops(
    hfsm::csr::build<2>(std::array<auto_entry, 0>{})));

static_assert(hfsm::structure::detail::no_auto_self_loops(
    hfsm::csr::build<2>(std::array{
        auto_entry{0, auto_row::make(1, kNoop)},
    })));

static_assert(!hfsm::structure::detail::no_auto_self_loops(
    hfsm::csr::build<2>(std::array{
        auto_entry{0, auto_row::make(0, kNoop)}, // from == to
    })));

static_assert(!hfsm::structure::detail::no_auto_self_loops(
    hfsm::csr::build<3>(std::array{
        auto_entry{0, auto_row::make(1, kNoop)},
        auto_entry{2, auto_row::make(2, kNoop)}, // self-loop anywhere in the table is caught
    })));

// ============================================================
// Integration: validate<FSM>() on well-formed machines.
// ============================================================

using M = hfsm::Machine<Ctx>;

struct Root  {};
struct A     {};
struct B     {};
struct C     {};
struct D     {};
struct EvT   {};
struct AutoT {};

// Event-driven only
using EventStates       = M::Root<hfsm::Composite<Root, A, B>>;
using EventTransitions  = M::Transitions<
    M::Transition<A, B, 1, EvT>,
    M::Transition<B, A, 2, EvT>
>;
using EventOnlyFSM = M::Tcontroller<EventStates, EventTransitions>;

// Mixed: event + automatic (auto goes C→D, not a self-loop)
using MixedStates      = M::Root<hfsm::Composite<Root, A, hfsm::Composite<B, C, D>>>;
using MixedTransitions = M::Transitions<
    M::Transition<A, B, 1, EvT>,
    M::AutomaticTransition<C, D, AutoT>
>;
using MixedFSM = M::Tcontroller<MixedStates, MixedTransitions>;

TEST(StructureValidate, EventOnlyMachinePasses)
{
    hfsm::structure::validate<EventOnlyFSM>();
    SUCCEED();
}

TEST(StructureValidate, MixedMachinePasses)
{
    hfsm::structure::validate<MixedFSM>();
    SUCCEED();
}

// ============================================================
// Negative cases — uncomment to verify compiler error messages:
//
// Duplicate (from, eventId):
//   using DupTransitions = M::Transitions<
//       M::Transition<A, B, 1, EvT>,
//       M::Transition<A, B, 1, EvT>
//   >;
//   // error: "duplicate (from, eventId) pair in transition table: second transition is unreachable"
//   hfsm::structure::validate<M::Tcontroller<EventStates, DupTransitions>>();
//
// Automatic self-loop:
//   using LoopTransitions = M::Transitions<M::AutomaticTransition<A, A, AutoT>>;
//   // error: "automatic transition self-loop detected: from == to causes an infinite loop"
//   hfsm::structure::validate<M::Tcontroller<EventStates, LoopTransitions>>();
// ============================================================