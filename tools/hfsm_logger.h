//   _   _  _____  ____   __  __
//  | | | ||  ___|/ ___| |  \/  |
//  | |_| || |_   \___ \ | |\/| |
//  |  _  ||  _|   ___) || |  | |
//  |_| |_||_|    |____/ |_|  |_|
//
//  HFSM — optional logging via declarative decoration.
//  https://github.com/brunoleppe/HFSM
//
//  SPDX-License-Identifier: MIT
//  Copyright (c) 2026 Bruno Leppe
//
//  Permission is hereby granted, free of charge, to any person obtaining a copy
//  of this software and associated documentation files (the "Software"), to deal
//  in the Software without restriction, including without limitation the rights
//  to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
//  copies of the Software, and to permit persons to whom the Software is
//  furnished to do so, subject to the following conditions:
//
//  The above copyright notice and this permission notice shall be included in all
//  copies or substantial portions of the Software.
//
//  THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
//  IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
//  FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
//  AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
//  LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
//  OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
//  SOFTWARE.

#ifndef HFSM_LOGGER_H
#define HFSM_LOGGER_H

// Logging utility for hfsm.
//
// This header is deliberately stream-free — it pulls in NO <iostream>/<ostream>, so it
// costs nothing on an MCU. Logging is delivered to a "sink" you carry in your Context;
// the default func_sink is just a function pointer you wire to RTT / UART / printf. If
// you want to log to a std::ostream on desktop, include "tools/hfsm_logger_stream.h",
// which adds the (heavier) stream_sink on top of this file.
//
//   struct AppCtx { hfsm::log::func_sink logger; /* ...app state... */ };
//   using States      = M::Root<...>;
//   using Transitions = M::Transitions<...>;
//   using FSM = hfsm::log::Controller<AppCtx&, Events, States, Transitions>;  // instead of M::Tcontroller
//
//   void uart_put(std::string_view s) { HAL_UART_Transmit(&huart, s.data(), s.size(), 10); }
//   AppCtx ctx{ hfsm::log::func_sink{&uart_put} };
//   FSM machine{ctx};   // that's the whole opt-in — every enter/exit/action now logs
//
// By default the sink is located at `ctx.logger`. If yours lives elsewhere, specialize
// hfsm::log::sink_access<YourCtx>. The sink only needs the on_* methods it wants to use;
// missing ones are detected and skipped, so a fully custom sink can implement just a
// couple. What is observable: enter, exit, update, guard (+result), action, and — for
// free — every hierarchical enter/exit along the LCA path. Not observable: an event that
// matched no transition (no user code runs, so nothing to wrap) — you will see its
// on_event submission followed by silence.

#include "hfsm.h"

#include <array>
#include <string_view>
#include <type_traits>

#include "third_party/nameof/nameof.hpp"

namespace hfsm::log
{
    // Where the sink lives inside your Context. Specialize if not `ctx.logger`.
    template <typename Ctx>
    struct sink_access
    {
        static constexpr auto& get(Ctx& c) noexcept { return c.logger; }
    };

    // --- Default logger
    struct EmptyLogger
    {
        EmptyLogger() noexcept = default;

        void on_enter(std::string_view s) {}
        void on_exit(std::string_view s) {}
        void on_update(std::string_view s) {}
        void on_action(std::string_view s) {}
        void on_guard(std::string_view s, bool r) {}

    private:
    };

    namespace detail
    {
        // nameof_type returns a string_view into static storage (never dangles). We trim the
        // namespace qualifier ourselves rather than use nameof_short_type, which returns a
        // by-value cstring — storing that in an `auto` variable template trips a Clang
        // deduced-type self-dependency error.
        template <typename T>
        constexpr std::string_view type_name() noexcept
        {
            return nameof::nameof_type<T>();
        }

        // Detect which on_* methods a logger actually provides, so users implement only what
        // they want and everything else is skipped at compile time.
        template <typename S, typename = void>
        struct has_enter : std::false_type
        {
        };
        template <typename S>
        struct has_enter<S, std::void_t<decltype(std::declval<S&>().on_enter(std::string_view{}))>> : std::true_type
        {
        };

        template <typename S, typename = void>
        struct has_exit : std::false_type
        {
        };
        template <typename S>
        struct has_exit<S, std::void_t<decltype(std::declval<S&>().on_exit(std::string_view{}))>> : std::true_type
        {
        };

        template <typename S, typename = void>
        struct has_update : std::false_type
        {
        };
        template <typename S>
        struct has_update<S, std::void_t<decltype(std::declval<S&>().on_update(std::string_view{}))>> : std::true_type
        {
        };

        template <typename S, typename = void>
        struct has_action : std::false_type
        {
        };
        template <typename S>
        struct has_action<S, std::void_t<decltype(std::declval<S&>().on_action(std::string_view{}))>> : std::true_type
        {
        };

        template <typename S, typename = void>
        struct has_guard : std::false_type
        {
        };
        template <typename S>
        struct has_guard<S, std::void_t<decltype(std::declval<S&>().on_guard(std::string_view{}, true))>>
            : std::true_type
        {
        };

        template <typename Ctx>
        decltype(auto) sink_of(void* c) noexcept
        {
            return sink_access<Ctx>::get(*static_cast<Ctx*>(c));
        }

        // Log, then delegate to exactly the function the core would have called.
        // Reusing Ctrl::enter_fn<Tag>() keeps the delegation DRY and inherits the core's own
        // signature checks and no-op fallbacks.
        template <typename Ctx, typename Ctrl, typename Tag>
        void logged_enter(void* c)
        {
            if constexpr (auto& s = sink_of<Ctx>(c); has_enter<std::remove_reference_t<decltype(s)>>::value)
            {
                s.on_enter(type_name<Tag>());
            }
            (Ctrl::template enter_fn<Tag>())(c);
        }

        template <typename Ctx, typename Ctrl, typename Tag>
        void logged_exit(void* c)
        {
            if constexpr (auto& s = sink_of<Ctx>(c); has_exit<std::remove_reference_t<decltype(s)>>::value)
            {
                s.on_exit(type_name<Tag>());
            }
            (Ctrl::template exit_fn<Tag>())(c);
        }

#if defined(HFSM_USE_DELTA_TIME)
        template <typename Ctx, typename Ctrl, typename Tag>
        void logged_update(void* c, delta_t delta)
        {
            if constexpr (auto& s = sink_of<Ctx>(c); has_update<std::remove_reference_t<decltype(s)>>::value)
            {
                s.on_update(type_name<Tag>());
            }
            (Ctrl::template update_fn<Tag>())(c, delta);
        }
#else
        template <typename Ctx, typename Ctrl, typename Tag>
        void logged_update(void* c)
        {
            if constexpr (auto& s = sink_of<Ctx>(c); has_update<std::remove_reference_t<decltype(s)>>::value)
            {
                s.on_update(type_name<Tag>());
            }
            (Ctrl::template update_fn<Tag>())(c);
        }
#endif

        template <typename Ctx, typename Ctrl, typename TT>
        bool logged_guard(void* c)
        {
            const bool r = (Ctrl::template guard_fn_for<TT>())(c);
            if constexpr (auto& s = sink_of<Ctx>(c); has_guard<std::remove_reference_t<decltype(s)>>::value)
            {
                s.on_guard(type_name<TT>(), r);
            }
            return r;
        }

        template <typename Ctx, typename Ctrl, typename TT>
        void logged_action(void* c)
        {
            if constexpr (auto& s = sink_of<Ctx>(c); has_action<std::remove_reference_t<decltype(s)>>::value)
            {
                s.on_action(type_name<TT>());
            }
            (Ctrl::template action_fn_for<TT>())(c);
        }

        template <typename Ctx, typename Ctrl, typename... Tags>
        constexpr std::array<base_controller::state_ops, sizeof...(Tags)> logged_state_ops(utils::list<Tags...>)
        {
            return {base_controller::state_ops{&logged_enter<Ctx, Ctrl, Tags>, &logged_exit<Ctx, Ctrl, Tags>,
                                               &logged_update<Ctx, Ctrl, Tags>}...};
        }

        // Only wrap guard/action when the transition type actually defines one; otherwise use
        // the core's no-ops so transitions with no guard never spam the sink.
        template <typename Ctx, typename Ctrl, typename TT>
        constexpr base_controller::transition_ops make_transition_ops()
        {
            base_controller::transition_ops ops{};
            if constexpr (Ctrl::template has_action<TT>::value)
            {
                ops.action = &logged_action<Ctx, Ctrl, TT>;
            }
            else
            {
                ops.action = &base_controller::noop_void;
            }
            if constexpr (Ctrl::template has_guard<TT>::value)
            {
                ops.guard = &logged_guard<Ctx, Ctrl, TT>;
            }
            else
            {
                ops.guard = &base_controller::noop_true;
            }
            return ops;
        }

        template <typename Ctx, typename Ctrl, typename... TTs>
        constexpr std::array<base_controller::transition_ops, sizeof...(TTs)> logged_transition_ops(utils::list<TTs...>)
        {
            return {make_transition_ops<Ctx, Ctrl, TTs>()...};
        }

        template <typename Ctx, typename Ctrl, typename StateTable>
        struct logged_state_ops_storage
        {
            static constexpr auto value = logged_state_ops<Ctx, Ctrl>(typename StateTable::Tags{});
        };

        template <typename Ctx, typename Ctrl, typename TransitionTable>
        struct logged_transition_ops_storage
        {
            static constexpr auto value =
                logged_transition_ops<Ctx, Ctrl>(typename TransitionTable::TransitionTypes{});
        };
    } // namespace detail


    template <typename Context, typename EventType, typename StateTable, typename TransitionTable>
    struct Controller : controller<Context, EventType>
    {
        using Base = controller<Context, EventType>;
        using raw_ctx = std::remove_reference_t<Context>;
        using Tags = typename StateTable::Tags;

        static constexpr auto parentTable = StateTable::parentTable();
        static constexpr auto initialStateTable = StateTable::initialStateTable();
        static constexpr auto eventRows = TransitionTable::template event_rows<StateTable>();
        static constexpr auto autoRows = TransitionTable::template auto_rows<StateTable>();

        using stateOpsStorage = detail::logged_state_ops_storage<raw_ctx, Base, StateTable>;
        using transitionOpsStorage = detail::logged_transition_ops_storage<raw_ctx, Base, TransitionTable>;

        static constexpr auto make_history_table() noexcept
        {
            std::array<int, StateTable::Size> arr{};
            for (auto& v : arr)
            {
                v = hierarchy::INVALID;
            }
            return arr;
        }

        int path[StateTable::Depth]{};
        std::array<int, StateTable::Size> historyTable{make_history_table()};

        explicit Controller(Context ctx_) :
            Base(ctx_, parentTable, initialStateTable, historyTable, path, stateOpsStorage::value,
                 eventRows.make_view(), autoRows.make_view(), transitionOpsStorage::value)
        {
        }

        template <typename T>
        [[nodiscard]] bool is_active_s() const
        {
            return this->is_active(StateTable::template index_of_v<T>);
        }

        template <typename T>
        [[nodiscard]] bool is_current_s() const
        {
            return StateTable::template index_of_v<T> == this->get_current_state();
        }
    };
} // namespace hfsm::log

#endif // HFSM_LOGGER_H
