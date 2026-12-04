//   _   _  _____  ____   __  __
//  | | | ||  ___|/ ___| |  \/  |
//  | |_| || |_   \___ \ | |\/| |
//  |  _  ||  _|   ___) || |  | |
//  |_| |_||_|    |____/ |_|  |_|
//
//  HFSM — a single-header hierarchical finite state machine for C++17.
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

#ifndef HFSM_H
#define HFSM_H

#if __cplusplus < 201703L
#error "hfsm requires C++17 or later"
#endif

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>
#include <utility>
#if __cplusplus >= 202002L
#include <span>
#endif

#include "csr.h"

// HFSM_USE_DELTA_TIME: opt-in to a delta-time parameter on update()/on_update().
// HFSM_DELTA_TIME_PRECISION: the delta_t type when HFSM_USE_DELTA_TIME is set (default double);
// define it to `float` before including this header if that's what your engine hands you.
// Header-only ODR note: every translation unit that includes hfsm.h must agree on this macro
// (and its precision) — a mismatch changes state_ops/controller layout and is a silent ODR violation.
#if defined(HFSM_USE_DELTA_TIME)
#ifndef HFSM_DELTA_TIME_PRECISION
#define HFSM_DELTA_TIME_PRECISION double
#endif
#endif

namespace hfsm
{
#if defined(HFSM_USE_DELTA_TIME)
    using delta_t = HFSM_DELTA_TIME_PRECISION;
#endif

#if __cplusplus < 202002L
    template <typename T>
    struct span
    {
        constexpr span() noexcept : ptr_(nullptr), size_(0) {}

        constexpr span(T* ptr, std::size_t size) noexcept : ptr_(ptr), size_(size) {}

        template <std::size_t N>
        constexpr span(T (&arr)[N]) noexcept : ptr_(arr), size_(N)
        {
        }

        template <std::size_t N>
        constexpr span(std::array<T, N>& arr) noexcept : ptr_(arr.data()), size_(N)
        {
        }

        // For span<const T const*> from const array<const T const*, N> (T already top-level const)
        template <std::size_t N>
        constexpr span(const std::array<T, N>& arr) noexcept : ptr_(arr.data()), size_(N)
        {
        }

        // For span<const T> from const array<T, N> (e.g. span<const int> from array<int>)
        template <typename U, std::size_t N, std::enable_if_t<std::is_same_v<std::remove_const_t<T>, U>, int> = 0>
        constexpr span(const std::array<U, N>& arr) noexcept : ptr_(arr.data()), size_(N)
        {
        }

        constexpr T* data() const noexcept { return ptr_; }
        constexpr std::size_t size() const noexcept { return size_; }
        constexpr bool empty() const noexcept { return size_ == 0; }
        constexpr T& operator[](std::size_t i) const noexcept { return ptr_[i]; }
        constexpr T* begin() const noexcept { return ptr_; }
        constexpr T* end() const noexcept { return ptr_ + size_; }

    private:
        T* ptr_;
        std::size_t size_;
    };
#else
    template <typename T>
    using span = std::span<T>;
#endif
    enum class transition_kind
    {
        normal,
        shallow,
        deep
    };

    struct hierarchy
    {
        const span<const int> parentTable;
        const span<const int> initialStateTable;
        span<int> historyTable;
        span<int> path;
        int currentState = 0;

        static constexpr int TOP_MOST_PARENT = -1;
        static constexpr int INVALID = -1;

        bool valid_state(int s) const { return s >= 0 && s < static_cast<int>(parentTable.size()); }

        hierarchy(span<const int> parentTable_, span<const int> initialStateTable_, span<int> historyTable_,
                  span<int> path_) :
            parentTable(parentTable_), initialStateTable(initialStateTable_), historyTable(historyTable_), path(path_)
        {
            for (int& entry : historyTable_)
                entry = INVALID;
        }


        hierarchy(const hierarchy& other, span<int> newHistoryTable, span<int> newPath) noexcept :
            parentTable(other.parentTable), initialStateTable(other.initialStateTable),
            historyTable(newHistoryTable), path(newPath), currentState(other.currentState)
        {
        }

        hierarchy& operator=(const hierarchy& other)
        {
            if (this == &other)
                return *this;
            assert(historyTable.size() == other.historyTable.size());
            currentState = other.currentState;
            for (std::size_t i = 0; i < historyTable.size(); ++i)
                historyTable[i] = other.historyTable[i];
            return *this;
        }

        int lca_compute(int a, int b) const
        {
            assert(valid_state(a) && valid_state(b));
            int ia = a;
            int ib = b;

            int depthA = 0;
            int depthB = 0;
            while (ia != TOP_MOST_PARENT)
            {
                ia = parentTable[ia];
                depthA++;
            }
            while (ib != TOP_MOST_PARENT)
            {
                ib = parentTable[ib];
                depthB++;
            }
            ia = a;
            ib = b;
            while (depthA > depthB)
            {
                --depthA;
                ia = parentTable[ia];
            }
            while (depthB > depthA)
            {
                ib = parentTable[ib];
                --depthB;
            }
            while (ia != ib)
            {
                ia = parentTable[ia];
                ib = parentTable[ib];
            }
            return ia;
        }

        int exit_path_compute(int a, int lca) const
        {
            assert(valid_state(a));
            int index = 0;
            while (a != lca)
            {
                assert(index < static_cast<int>(path.size()));
                path[index] = a;
                a = parentTable[a];
                index++;
            }
            return index;
        }

        int entry_path_compute(int a, int lca) const
        {
            int index = exit_path_compute(a, lca);
            int p1 = 0;
            int p2 = index - 1;
            while (p1 < p2)
            {
                std::swap(path[p1], path[p2]);
                p1++;
                p2--;
            }
            return index;
        }

        int initial_path_compute(int a, int startIndex = 0) const
        {
            assert(valid_state(a));
            int n = startIndex;
            a = initialStateTable[a];
            while (a != INVALID)
            {
                assert(n < static_cast<int>(path.size()));
                path[n] = a;
                a = initialStateTable[a];
                n++;
            }
            return n - startIndex;
        }

        int shallow_history_path_compute(int a) const
        {
            assert(valid_state(a));
            int s = historyTable[a];
            if (s == INVALID)
                return initial_path_compute(a);
            assert(!path.empty());
            path[0] = s;
            int rest = is_composite(s) ? initial_path_compute(s, 1) : 0;
            return 1 + rest;
        }

        int deep_history_path_compute(int a) const
        {
            assert(valid_state(a));
            int s = historyTable[a];
            if (s == INVALID) // subtree was never entered; fall back to static initial-state chain
                return initial_path_compute(a);
            int n = 0;
            while (s != INVALID)
            {
                assert(valid_state(s));
                assert(n < static_cast<int>(path.size()));
                path[n] = s;
                n++;
                s = historyTable[s];
            }
            return n;
        }

        void enter(int s)
        {
            assert(valid_state(s));
            int parent = parentTable[s];
            if (parent != TOP_MOST_PARENT)
                historyTable[parent] = s;
            currentState = s;
        }

        int transition_lca(int next) const
        {
            assert(valid_state(next));
            // self-transition: use parent as LCA so the state fully exits and re-enters.
            return (next == currentState) ? parentTable[next] : lca_compute(currentState, next);
        }

        int descend_path_compute(int next, transition_kind kind) const
        {
            switch (kind)
            {
            case transition_kind::shallow:
                return shallow_history_path_compute(next);
            case transition_kind::deep:
                return deep_history_path_compute(next);
            default:
                return initial_path_compute(next);
            }
        }

        bool is_active(int s) const
        {
            assert(valid_state(s));
            if (s == currentState)
                return true;
            int a = parentTable[currentState];
            while (a != INVALID)
            {
                if (a == s)
                    return true;
                a = parentTable[a];
            }
            return false;
        }

        bool is_composite(int s) const
        {
            assert(valid_state(s));
            return initialStateTable[s] != INVALID;
        }
    };

    struct base_controller
    {
        using state_fn = void (*)(void* ctx_);
        using guard_fn = bool (*)(void* ctx_);
        using action_fn = void (*)(void* ctx_);
#if defined(HFSM_USE_DELTA_TIME)
        using update_fn_t = void (*)(void* ctx_, delta_t delta);
#else
        using update_fn_t = state_fn;
#endif

        struct state_ops
        {
            state_fn enter = nullptr;
            state_fn exit = nullptr;
            update_fn_t update = nullptr;
        };

        struct transition_ops
        {
            action_fn action = nullptr;
            guard_fn guard = nullptr;
        };

        static void noop_void(void*) {}
        static bool noop_true(void*) { return true; }
#if defined(HFSM_USE_DELTA_TIME)
        static void noop_update(void*, delta_t) {}
#endif

        struct base_auto_row
        {
            int to = 0;
            transition_kind kind = transition_kind::normal;
            int transitionIdx = 0;

            constexpr base_auto_row() = default;

            constexpr base_auto_row(int to_, transition_kind kind_, int transitionIdx_) :
                to(to_), kind(kind_), transitionIdx(transitionIdx_)
            {
            }

            static constexpr base_auto_row make(int to, int transitionIdx,
                                                 transition_kind kind = transition_kind::normal)
            {
                return base_auto_row(to, kind, transitionIdx);
            }
        };

        struct base_row : base_auto_row
        {
            int eventId{};
            unsigned internal : 1;

            constexpr base_row() : internal(0) {}

            constexpr base_row(int to_, int eventId_, bool internal_, transition_kind kind_, int transitionIdx_) :
                base_auto_row(to_, kind_, transitionIdx_), eventId(eventId_), internal(internal_)
            {
            }

            static constexpr base_row make_normal(int to, int eventId, int transitionIdx,
                                                   transition_kind kind = transition_kind::normal)
            {
                return base_row(to, eventId, false, kind, transitionIdx);
            }

            static constexpr base_row make_internal(int eventId, int transitionIdx,
                                                     transition_kind kind = transition_kind::normal)
            {
                return base_row(hierarchy::INVALID, eventId, true, kind, transitionIdx);
            }
        };

        base_controller(span<const int> parentTable_, span<const int> initialStateTable_, span<int> historyTable_,
                   span<int> path_, span<const state_ops> stateTable_, csr::view<base_row> transitionTable_,
                   csr::view<base_auto_row> autoTransitionTable_, span<const transition_ops> transitionOpsTable_) :
            h(parentTable_, initialStateTable_, historyTable_, path_), stateTable(stateTable_),
            transitionTable(transitionTable_), autoTransitionTable(autoTransitionTable_),
            transitionOpsTable(transitionOpsTable_)
        {
        }

    protected:

        base_controller(const base_controller& other, span<int> newHistoryTable, span<int> newPath, void* newCtxPtr) :
            h(other.h, newHistoryTable, newPath), stateTable(other.stateTable), transitionTable(other.transitionTable),
            autoTransitionTable(other.autoTransitionTable), transitionOpsTable(other.transitionOpsTable),
            pendingEvent(other.pendingEvent), hasPendingEvent(other.hasPendingEvent), initialized(other.initialized)
        {
            ctx_ptr = newCtxPtr;
        }

        base_controller(base_controller&& other, span<int> newHistoryTable, span<int> newPath, void* newCtxPtr) noexcept :
            h(other.h, newHistoryTable, newPath), stateTable(other.stateTable), transitionTable(other.transitionTable),
            autoTransitionTable(other.autoTransitionTable), transitionOpsTable(other.transitionOpsTable),
            pendingEvent(other.pendingEvent), hasPendingEvent(other.hasPendingEvent), initialized(other.initialized)
        {
            ctx_ptr = newCtxPtr;
        }

        base_controller& operator=(const base_controller& other)
        {
            if (this == &other)
                return *this;
            h = other.h;
            pendingEvent = other.pendingEvent;
            hasPendingEvent = other.hasPendingEvent;
            initialized = other.initialized;
            return *this;
        }

        base_controller& operator=(base_controller&& other) noexcept { return *this = other; }

    public:

        // Returns false if the pending slot is occupied; caller retains the event and retries.
        bool on_event(int eventId)
        {
            if (hasPendingEvent)
                return false;
            pendingEvent = eventId;
            hasPendingEvent = true;
            return true;
        }

        // Clock tick: initializes on the first call, then: pending event → auto-transitions → on_update.
        // Dispatching first means the tick that follows on_event() already runs in the state the
        // transition entered, rather than ticking the state being left.
        // on_update runs on every active state, outermost-in: root ancestor first, active leaf last.
#if defined(HFSM_USE_DELTA_TIME)
        void update(delta_t delta)
#else
        void update()
#endif
        {
            if (!initialized)
            {
                stateTable[h.currentState].enter(ctx_ptr);
                h.enter(h.currentState);
                enter_path(h.initial_path_compute(h.currentState));
                initialized = true;
            }

            if (hasPendingEvent)
            {
                int ev = pendingEvent;
                hasPendingEvent = false;
                dispatch_event(ev);
            }

            process_automatic();
#if defined(HFSM_USE_DELTA_TIME)
            update_active_chain(delta);
#else
            update_active_chain();
#endif
        }

        int get_current_state() const { return h.currentState; }
        bool is_active(const int state) const { return h.is_active(state); }

        // --- Serialization: the engine provides the data, you persist it however you want.
        // save() hands your sink the active state + history; restore()/restore_cascade()
        // rebuild from values you read back (range-checked; machine untouched if invalid).
        template <typename Sink>
        void save(Sink&& sink) const
        {
            sink(h.currentState,  static_cast<const int*>(h.historyTable.data()), h.historyTable.size());
        }

        bool restore(int currentState, const int* history, std::size_t count)
        {
            return restore_impl(currentState, history, count, false);
        }

        bool restore_cascade(int currentState, const int* history, std::size_t count)
        {
            return restore_impl(currentState, history, count, true);
        }

    protected:
        void* ctx_ptr = nullptr;

    private:
        void replay_enter_path()
        {
            const int n = h.entry_path_compute(h.currentState, hierarchy::TOP_MOST_PARENT);
            for (int i = 0; i < n; ++i)
                stateTable[h.path[i]].enter(ctx_ptr);
        }

        bool restore_impl(int currentState, const int* history, std::size_t count, bool cascade)
        {
            const std::size_t n = h.historyTable.size();
            if (history == nullptr || count != n)
                return false;
            if (currentState < 0 || currentState >= static_cast<int>(n))
                return false;
            for (std::size_t i = 0; i < n; ++i)
                if (history[i] < hierarchy::INVALID || history[i] >= static_cast<int>(n))
                    return false;

            for (std::size_t i = 0; i < n; ++i)
                h.historyTable[i] = history[i];
            h.currentState = currentState;
            initialized = true;
            // resume as an initialized machine; no initial entry cascade
            hasPendingEvent = false;
            // drop any stale queued event
            if (cascade)
                replay_enter_path();
            return true;
        }

        // Ticks the whole active chain outermost-in (root ancestor → active leaf), so a composite
        // can run per-tick behaviour shared by its children. Safe to reuse h.path here: on_update
        // can only queue an event, never re-enter the engine, so nothing clobbers the buffer mid-walk.
#if defined(HFSM_USE_DELTA_TIME)
        void update_active_chain(delta_t delta)
        {
            const int n = h.entry_path_compute(h.currentState, hierarchy::TOP_MOST_PARENT);
            for (int i = 0; i < n; ++i)
                stateTable[h.path[i]].update(ctx_ptr, delta);
        }
#else
        void update_active_chain()
        {
            const int n = h.entry_path_compute(h.currentState, hierarchy::TOP_MOST_PARENT);
            for (int i = 0; i < n; ++i)
                stateTable[h.path[i]].update(ctx_ptr);
        }
#endif

        void enter_path(int n)
        {
            for (int i = 0; i < n; i++)
            {
                int s = h.path[i];
                stateTable[s].enter(ctx_ptr);
                h.enter(s);
            }
        }

        void process_automatic()
        {
            bool fired = true;
            while (fired)
            {
                fired = false;
                int s = h.currentState;
                while (s != hierarchy::TOP_MOST_PARENT)
                {
                    bool found = false;
                    for (const base_auto_row& r : autoTransitionTable.slice(s))
                    {
                        if (!transitionOpsTable[r.transitionIdx].guard(ctx_ptr))
                            continue;
                        fire(r);
                        fired = true;
                        found = true;
                        break;
                    }
                    if (found)
                        break;
                    s = h.parentTable[s];
                }
            }
        }

        void dispatch_event(int eventId)
        {
            int s = h.currentState;
            while (s != hierarchy::TOP_MOST_PARENT)
            {
                for (const base_row& r : transitionTable.slice(s))
                {
                    if (r.eventId != eventId)
                        continue;
                    if (!transitionOpsTable[r.transitionIdx].guard(ctx_ptr))
                        continue;
                    if (r.internal)
                        transitionOpsTable[r.transitionIdx].action(ctx_ptr);
                    else
                        fire(r);
                    return;
                }
                s = h.parentTable[s];
            }
        }

        void fire(const base_auto_row& r)
        {
            const int next = r.to;
            const int lca = h.transition_lca(next);
            const int exitPathLen = h.exit_path_compute(h.currentState, lca);
            for (int i = 0; i < exitPathLen; i++)
                stateTable[h.path[i]].exit(ctx_ptr);
            transitionOpsTable[r.transitionIdx].action(ctx_ptr);
            enter_path(h.entry_path_compute(next, lca));
            if (h.is_composite(next))
                enter_path(h.descend_path_compute(next, r.kind));
        }

        hierarchy h;

        const span<const state_ops> stateTable;
        const csr::view<base_row> transitionTable;
        const csr::view<base_auto_row> autoTransitionTable;
        const span<const transition_ops> transitionOpsTable;

        int pendingEvent{};
        bool hasPendingEvent = false;
        bool initialized = false;
    };

    namespace detail
    {
        template <typename T, typename = void>
        struct is_complete : std::false_type {};
        template <typename T>
        struct is_complete<T, std::void_t<decltype(sizeof(T))>> : std::true_type {};

        template <typename T>
        inline constexpr bool is_complete_v = is_complete<T>::value;

        struct any_arg
        {
            template <typename U>
            operator U&() const;
            template <typename U>
            operator U&&() const;
        };

        template <typename StateTable>
        struct state_ops_storage
        {
            static constexpr auto value = StateTable::state_ops_table();
        };

        template <typename TransitionTable>
        struct transition_ops_storage
        {
            static constexpr auto value = TransitionTable::transition_ops_table();
        };
    } // namespace detail

    template <typename Context, typename EventType = int>
    struct controller : base_controller
    {
        // Strips reference so we can form a plain pointer for the void* round-trip.
        using raw_ctx = std::remove_reference_t<Context>;

        template <typename T, typename = void>
        struct has_enter : std::false_type {};
        template <typename T>
        struct has_enter<T, std::void_t<decltype(T::on_enter(std::declval<raw_ctx&>()))>> : std::true_type {};

        template <typename T, typename = void>
        struct has_exit : std::false_type {};
        template <typename T>
        struct has_exit<T, std::void_t<decltype(T::on_exit(std::declval<raw_ctx&>()))>> : std::true_type {};

        template <typename T, typename = void>
        struct has_update : std::false_type {};
#if defined(HFSM_USE_DELTA_TIME)
        template <typename T>
        struct has_update<T, std::void_t<decltype(T::on_update(std::declval<raw_ctx&>(), std::declval<delta_t>()))>>
            : std::true_type {};
#else
        template <typename T>
        struct has_update<T, std::void_t<decltype(T::on_update(std::declval<raw_ctx&>()))>> : std::true_type {};
#endif

        template <typename T, typename = void>
        struct has_guard : std::false_type {};
        template <typename T>
        struct has_guard<T, std::void_t<decltype(T::on_guard(std::declval<raw_ctx&>()))>> : std::true_type {};

        template <typename T, typename = void>
        struct has_action : std::false_type {};
        template <typename T>
        struct has_action<T, std::void_t<decltype(T::on_action(std::declval<raw_ctx&>()))>> : std::true_type {};

        template <typename T, typename = void>
        struct has_enter_any : std::false_type {};
        template <typename T>
        struct has_enter_any<T, std::void_t<decltype(&T::on_enter)>> : std::true_type {};

        template <typename T, typename = void>
        struct has_exit_any : std::false_type {};
        template <typename T>
        struct has_exit_any<T, std::void_t<decltype(&T::on_exit)>> : std::true_type {};

        template <typename T, typename = void>
        struct has_update_any : std::false_type {};
        template <typename T>
        struct has_update_any<T, std::void_t<decltype(&T::on_update)>> : std::true_type {};

        template <typename T, typename = void>
        struct has_guard_any : std::false_type {};
        template <typename T>
        struct has_guard_any<T, std::void_t<decltype(&T::on_guard)>> : std::true_type {};

        template <typename T, typename = void>
        struct has_action_any : std::false_type {};
        template <typename T>
        struct has_action_any<T, std::void_t<decltype(&T::on_action)>> : std::true_type {};

        template <typename T, typename = void>
        struct has_enter_loose : std::false_type {};
        template <typename T>
        struct has_enter_loose<T, std::void_t<decltype(T::on_enter(detail::any_arg{}))>> : std::true_type {};

        template <typename T, typename = void>
        struct has_exit_loose : std::false_type {};
        template <typename T>
        struct has_exit_loose<T, std::void_t<decltype(T::on_exit(detail::any_arg{}))>> : std::true_type {};

        template <typename T, typename = void>
        struct has_update_loose : std::false_type {};
#if defined(HFSM_USE_DELTA_TIME)
        template <typename T>
        struct has_update_loose<T, std::void_t<decltype(T::on_update(detail::any_arg{}, detail::any_arg{}))>>
            : std::true_type {};
#else
        template <typename T>
        struct has_update_loose<T, std::void_t<decltype(T::on_update(detail::any_arg{}))>> : std::true_type {};
#endif

        template <typename T, typename = void>
        struct has_guard_loose : std::false_type {};
        template <typename T>
        struct has_guard_loose<T, std::void_t<decltype(T::on_guard(detail::any_arg{}))>> : std::true_type {};

        template <typename T, typename = void>
        struct has_action_loose : std::false_type {};
        template <typename T>
        struct has_action_loose<T, std::void_t<decltype(T::on_action(detail::any_arg{}))>> : std::true_type {};

        template <typename T>
        static constexpr bool declares_enter = has_enter_any<T>::value || has_enter_loose<T>::value;
        template <typename T>
        static constexpr bool declares_exit = has_exit_any<T>::value || has_exit_loose<T>::value;
        template <typename T>
        static constexpr bool declares_update = has_update_any<T>::value || has_update_loose<T>::value;
        template <typename T>
        static constexpr bool declares_guard = has_guard_any<T>::value || has_guard_loose<T>::value;
        template <typename T>
        static constexpr bool declares_action = has_action_any<T>::value || has_action_loose<T>::value;

        template <typename T>
        static void call_enter(void* ctx_) { T::on_enter(*static_cast<raw_ctx*>(ctx_)); }

        template <typename T>
        static void call_exit(void* ctx_) { T::on_exit(*static_cast<raw_ctx*>(ctx_)); }

#if defined(HFSM_USE_DELTA_TIME)
        template <typename T>
        static void call_update(void* ctx_, delta_t delta) { T::on_update(*static_cast<raw_ctx*>(ctx_), delta); }
#else
        template <typename T>
        static void call_update(void* ctx_) { T::on_update(*static_cast<raw_ctx*>(ctx_)); }
#endif

        template <typename T>
        static bool call_guard(void* ctx_) { return T::on_guard(*static_cast<raw_ctx*>(ctx_)); }

        template <typename T>
        static void call_action(void* ctx_) { T::on_action(*static_cast<raw_ctx*>(ctx_)); }

        template <typename T>
        static constexpr state_fn enter_fn()
        {
            if constexpr (has_enter<T>::value) return &call_enter<T>;
            else
            {
                static_assert(!declares_enter<T>,
                    "T::on_enter exists but doesn't match the required signature "
                    "static void on_enter(Context) ");
                return &noop_void;
            }
        }

        template <typename T>
        static constexpr state_fn exit_fn()
        {
            if constexpr (has_exit<T>::value) return &call_exit<T>;
            else
            {
                static_assert(!declares_exit<T>,
                    "T::on_exit exists but doesn't match the required signature "
                    "static void on_exit(Context) ");
                return &noop_void;
            }
        }

        template <typename T>
        static constexpr update_fn_t update_fn()
        {
            if constexpr (has_update<T>::value) return &call_update<T>;
            else
            {
#if defined(HFSM_USE_DELTA_TIME)
                static_assert(!declares_update<T>,
                    "T::on_update exists but doesn't match the required signature "
                    "static void on_update(Context, delta_t) ");
                return &noop_update;
#else
                static_assert(!declares_update<T>,
                    "T::on_update exists but doesn't match the required signature "
                    "static void on_update(Context) ");
                return &noop_void;
#endif
            }
        }

        template <typename T>
        static constexpr guard_fn guard_fn_for()
        {
            if constexpr (has_guard<T>::value) return &call_guard<T>;
            else
            {
                static_assert(!declares_guard<T>,
                    "T::on_guard exists but doesn't match the required signature "
                    "static bool on_guard(Context) ");
                return &noop_true;
            }
        }

        template <typename T>
        static constexpr action_fn action_fn_for()
        {
            if constexpr (has_action<T>::value) return &call_action<T>;
            else
            {
                static_assert(!declares_action<T>,
                    "T::on_action exists but doesn't match the required signature "
                    "static void on_action(Context) ");
                return &noop_void;
            }
        }

        template <typename T>
        static constexpr state_ops make_state_ops()
        {
            static_assert(detail::is_complete_v<T>,
                "hfsm: this state type is incomplete where the machine's tables are built, so its "
                "on_enter/on_exit/on_update cannot be seen and would silently become no-ops. "
                "Define the state before the machine type is used (a forward declaration is not enough).");
            return state_ops{enter_fn<T>(), exit_fn<T>(), update_fn<T>()};
        }

        template <typename T>
        static constexpr transition_ops make_transition_ops()
        {
            static_assert(detail::is_complete_v<T>,
                "hfsm: this transition type is incomplete where the machine's tables are built, so its "
                "on_guard/on_action cannot be seen and would silently become no-ops. "
                "Define the transition type before the machine type is used "
                "(a forward declaration is not enough).");
            return transition_ops{action_fn_for<T>(), guard_fn_for<T>()};
        }

        bool on_event(EventType eventId) { return base_controller::on_event(static_cast<int>(eventId)); }

        controller(Context ctx_, span<const int> parentTable_, span<const int> initialStateTable_, span<int> historyTable_,
                   span<int> path_, span<const state_ops> stateTable_, csr::view<base_row> transitionTable_,
                   csr::view<base_auto_row> autoTransitionTable_, span<const transition_ops> transitionOpsTable_) :
            base_controller(parentTable_, initialStateTable_, historyTable_, path_, stateTable_, transitionTable_,
                             autoTransitionTable_, transitionOpsTable_),
            ctx(ctx_)
        {
            // ctx member is now initialized; safe to take its stable address.
            this->ctx_ptr = &this->ctx;
        }

    protected:

        controller(const controller& other, span<int> newHistoryTable, span<int> newPath) :
            base_controller(other, newHistoryTable, newPath, nullptr), ctx(other.ctx)
        {
            this->ctx_ptr = &this->ctx;
        }

        controller(controller&& other, span<int> newHistoryTable, span<int> newPath) noexcept :
            base_controller(std::move(other), newHistoryTable, newPath, nullptr), ctx(std::move(other.ctx))
        {
            this->ctx_ptr = &this->ctx;
        }

    public:
        controller& operator=(const controller& other)
        {
            if (this == &other)
                return *this;
            ctx = other.ctx;
            base_controller::operator=(other);
            return *this;
        }

        controller& operator=(controller&& other) noexcept
        {
            if (this == &other)
                return *this;
            ctx = std::move(other.ctx);
            base_controller::operator=(std::move(other));
            return *this;
        }

    private:
        Context ctx;
    };

    template <typename Self, typename First, typename... Rest>
    struct Composite
    {
    };

    namespace utils
    {
        ////////////////////////////////////////////////////////////////////////////////////////////////////////////////

        template <typename... Ts>
        struct list
        {
        };

        template <typename A, typename B>
        struct list_concat;

        template <typename... As, typename... Bs>
        struct list_concat<list<As...>, list<Bs...>>
        {
            using type = list<As..., Bs...>;
        };

        template <typename A, typename B>
        using list_concat_t = typename list_concat<A, B>::type;

        struct list_none
        {
        };

        template <typename T, typename List>
        struct list_index_of;

        template <typename T, typename... Ts>
        struct list_index_of<T, list<Ts...>>
        {
            static constexpr int find()
            {
                constexpr bool matches[] = {std::is_same_v<T, Ts>..., false};
                for (int i = 0; i < static_cast<int>(sizeof...(Ts)); i++)
                {
                    if (matches[i])
                        return i;
                }
                return -1;
            }

            static constexpr int value = find();
            // a typo'd tag - one not in the tree - lands here as a compile error.
            static_assert(value != -1, "unknown type referenced");
        };

        template <typename T, typename List>
        struct list_resolve_index
        {
            static constexpr int value = list_index_of<T, List>::value;
        };

        template <typename List>
        struct list_resolve_index<list_none, List>
        {
            static constexpr int value = -1;
        };

        template <typename T, typename List>
        inline constexpr int resolve_index_v = list_resolve_index<T, List>::value;

        ////////////////////////////////////////////////////////////////////////////////////////////////////////////////

        template <typename T, typename List>
        struct list_contains;

        template <typename T, typename... Ts>
        struct list_contains<T, list<Ts...>> : std::bool_constant<(std::is_same_v<T, Ts> || ...)>
        {
        };

        template <typename T, typename List>
        inline constexpr bool list_contains_v = list_contains<T, List>::value;

        template <typename List>
        struct list_size;

        template <typename... Ts>
        struct list_size<list<Ts...>>
        {
            static constexpr std::size_t value = sizeof...(Ts);
        };

        template <typename List>
        inline constexpr std::size_t list_size_v = list_size<List>::value;

        template <typename List>
        struct make_unique;

        template <>
        struct make_unique<list<>>
        {
            using type = list<>;
        };

        template <typename T, typename... Rest>
        struct make_unique<list<T, Rest...>>
        {
        private:
            using rest_unique = typename make_unique<list<Rest...>>::type;

        public:
            using type = std::conditional_t<list_contains_v<T, rest_unique>, rest_unique,
                                             list_concat_t<list<T>, rest_unique>>;
        };

        template <typename List>
        using make_unique_t = typename make_unique<List>::type;

        ////////////////////////////////////////////////////////////////////////////////////////////////////////////////

        template <typename Tag, typename Parent, typename InitialChild = list_none>
        struct flat_entry
        {
        };

        template <typename Parent, typename... Nodes>
        struct flatten_siblings;

        template <typename Parent, typename Node>
        struct flatten_node
        {
            using type = list<flat_entry<Node, Parent>>;
        };

        template <typename Parent>
        struct flatten_siblings<Parent>
        {
            using type = list<>;
        };

        template <typename Parent, typename Node, typename... Rest>
        struct flatten_siblings<Parent, Node, Rest...>
        {
            using type = list_concat_t<typename flatten_node<Parent, Node>::type,
                                       typename flatten_siblings<Parent, Rest...>::type>;
        };

        template <typename Node>
        struct node_tag
        {
            using type = Node;
        };

        template <typename Self, typename First, typename... Rest>
        struct node_tag<Composite<Self, First, Rest...>>
        {
            using type = Self;
        };

        template <typename Node>
        using node_tag_t = typename node_tag<Node>::type;

        template <typename Parent, typename Self, typename First, typename... Rest>
        struct flatten_node<Parent, Composite<Self, First, Rest...>>
        {
            using type = list_concat_t<list<flat_entry<Self, Parent, node_tag_t<First>>>,
                                       typename flatten_siblings<Self, First, Rest...>::type>;
        };

        template <typename... States>
        using flatten_t = typename flatten_siblings<list_none, States...>::type;

        ////////////////////////////////////////////////////////////////////////////////////////////////////////////////

        template <typename Entry>
        struct tag_of;

        template <typename Tag, typename Parent, typename InitialChild>
        struct tag_of<flat_entry<Tag, Parent, InitialChild>>
        {
            using type = Tag;
        };

        template <typename Entry>
        using tag_of_t = typename tag_of<Entry>::type;

        ////////////////////////////////////////////////////////////////////////////////////////////////////////////////

        template <typename Entry>
        struct parent_of;

        template <typename Tag, typename Parent, typename InitialChild>
        struct parent_of<flat_entry<Tag, Parent, InitialChild>>
        {
            using type = Parent;
        };

        template <typename Entry>
        using parent_of_t = typename parent_of<Entry>::type;

        ////////////////////////////////////////////////////////////////////////////////////////////////////////////////

        template <typename Entry>
        struct initial_child_of;

        template <typename Tag, typename Parent, typename InitialChild>
        struct initial_child_of<flat_entry<Tag, Parent, InitialChild>>
        {
            using type = InitialChild;
        };

        template <typename Entry>
        using initial_child_of_t = typename initial_child_of<Entry>::type;

        template <std::size_t N>
        constexpr int compute_depth(const std::array<int, N>& parentTable)
        {
            int maxDepth = 0;
            for (std::size_t i = 0; i < N; i++)
            {
                int depth = 0;
                int p = static_cast<int>(i);
                while (p != -1)
                {
                    p = parentTable[p];
                    depth++;
                }
                if (depth > maxDepth)
                    maxDepth = depth;
            }
            return maxDepth;
        }

        ////////////////////////////////////////////////////////////////////////////////////////////////////////////////

        template <typename List>
        struct is_unique;

        template <>
        struct is_unique<list<>> : std::true_type
        {
        };

        template <typename T, typename... Rest>
        struct is_unique<list<T, Rest...>>
            : std::bool_constant<(!std::is_same_v<T, Rest> && ...) && is_unique<list<Rest...>>::value>
        {
        };

        ////////////////////////////////////////////////////////////////////////////////////////////////////////////////

        template <typename FlatList>
        struct StateTable;

        template <typename... Entries>
        struct StateTable<list<Entries...>>
        {
            using Tags = list<tag_of_t<Entries>...>;
            static constexpr int Size = sizeof...(Entries);

            static_assert(Size <= std::numeric_limits<int>::max(), "too many states for int-based HFSM indices");
            static_assert(is_unique<Tags>::value, "duplicate state tag in HFSM tree");

            template <typename Tag>
            static constexpr int index_of_v = list_index_of<Tag, Tags>::value;

            static constexpr std::array<int, Size> parentTable()
            {
                return {resolve_index_v<parent_of_t<Entries>, Tags>...};
            }

            static constexpr std::array<int, Size> initialStateTable()
            {
                return {resolve_index_v<initial_child_of_t<Entries>, Tags>...};
            }

            static constexpr int Depth = compute_depth(parentTable());
        };

        ////////////////////////////////////////////////////////////////////////////////////////////////////////////////

        template <typename... States>
        using Root = StateTable<flatten_t<States...>>;
    } // namespace utils

    template <typename Context_, typename EventType = int>
    struct Machine
    {
        template<typename From, typename To, EventType EventId, typename TransitionType, transition_kind Kind, bool Internal, bool Automatic, bool HasEvent>
        struct BaseTransition
        {
            struct Meta
            {
                using FromState = From;
                using ToState = To;
                using transition_type = TransitionType;
                static constexpr transition_kind kind = Kind;
                static constexpr EventType eventId = EventId;
                static constexpr bool internal = Internal;
                static constexpr bool automatic = Automatic;
                static constexpr bool has_event = HasEvent;
            };
        };

        template <typename From, typename To, EventType EventId, typename TransitionType,
                  transition_kind Kind = transition_kind::normal>
        struct Transition : BaseTransition<From, To, EventId, TransitionType, Kind, false, false, true>
        {

        };

        template <typename From, EventType EventId, typename TransitionType>
        struct InternalTransition : BaseTransition<From, From, EventId, TransitionType, transition_kind::normal, true, false, true>
        {

        };

        template <typename From, typename To, typename TransitionType, transition_kind Kind = transition_kind::normal>
        struct AutomaticTransition : BaseTransition<From, To, EventType{}, TransitionType, Kind, false, true, false>
        {

        };

        template <typename... States>
        struct Root : utils::Root<States...>
        {
            static_assert(sizeof...(States) > 0, "Machine::Root requires at least one state");

            using Base = utils::Root<States...>;

            static constexpr std::array<base_controller::state_ops, Base::Size> state_ops_table()
            {
                return state_ops_of(typename Base::Tags{});
            }

        private:
            template <typename... Tags>
            static constexpr std::array<base_controller::state_ops, sizeof...(Tags)>
            state_ops_of(utils::list<Tags...>)
            {
                return {controller<Context_, EventType>::template make_state_ops<Tags>()...};
            }
        };

        template <typename... Entries>
        struct Transitions
        {
            // Compile-time list of every transition's Meta, for tooling (e.g. diagram export).
            using metas = utils::list<typename Entries::Meta...>;

            using TransitionTypes = utils::make_unique_t<utils::list<typename Entries::Meta::transition_type...>>;

            static constexpr std::array<base_controller::transition_ops, utils::list_size_v<TransitionTypes>>
            transition_ops_table()
            {
                return transition_ops_of(TransitionTypes{});
            }

        private:
            template <typename T>
            struct is_auto : std::false_type
            {
            };

            template <typename From, typename To, typename TT, transition_kind Kind>
            struct is_auto<AutomaticTransition<From, To, TT, Kind>> : std::true_type
            {
            };

            static constexpr std::size_t AutoCount = (0 + ... + (is_auto<Entries>::value ? 1 : 0));
            static constexpr std::size_t EventCount = sizeof...(Entries) - AutoCount;

            template <typename... Ts>
            static constexpr std::array<base_controller::transition_ops, sizeof...(Ts)>
            transition_ops_of(utils::list<Ts...>)
            {
                return {controller<Context_, EventType>::template make_transition_ops<Ts>()...};
            }

        public:
            template <typename StateTable>
            static constexpr csr::table<base_controller::base_row, static_cast<std::size_t>(StateTable::Size), EventCount>
            event_rows()
            {
                std::array<csr::entry<base_controller::base_row>, EventCount> raw{};
                if constexpr (EventCount > 0)
                {
                    using Tags = typename StateTable::Tags;
                    std::size_t idx = 0;
                    auto fill = [&](auto entry)
                    {
                        using E = decltype(entry);
                        if constexpr (!is_auto<E>::value)
                            raw[idx++] = make_row<Tags>(entry);
                    };
                    (fill(Entries{}), ...);
                }
                return csr::build<static_cast<std::size_t>(StateTable::Size)>(raw);
            }

            template <typename StateTable>
            static constexpr csr::table<base_controller::base_auto_row, static_cast<std::size_t>(StateTable::Size),
                                        AutoCount>
            auto_rows()
            {
                std::array<csr::entry<base_controller::base_auto_row>, AutoCount> raw{};
                if constexpr (AutoCount > 0)
                {
                    using Tags = typename StateTable::Tags;
                    std::size_t idx = 0;
                    auto fill = [&](auto entry)
                    {
                        using E = decltype(entry);
                        if constexpr (is_auto<E>::value)
                            raw[idx++] = make_auto_row<Tags>(entry);
                    };
                    (fill(Entries{}), ...);
                }
                return csr::build<static_cast<std::size_t>(StateTable::Size)>(raw);
            }

        private:
            template <typename Tags, typename From, typename To, EventType EventId, typename TransitionType,
                      transition_kind Kind>
            static constexpr csr::entry<base_controller::base_row>
            make_row(Transition<From, To, EventId, TransitionType, Kind>)
            {
                return {utils::resolve_index_v<From, Tags>,
                        base_controller::base_row::make_normal(utils::resolve_index_v<To, Tags>,
                                                               static_cast<int>(EventId),
                                                               utils::resolve_index_v<TransitionType, TransitionTypes>,
                                                               Kind)};
            }

            template <typename Tags, typename From, EventType EventId, typename TransitionType>
            static constexpr csr::entry<base_controller::base_row>
            make_row(InternalTransition<From, EventId, TransitionType>)
            {
                return {utils::resolve_index_v<From, Tags>,
                        base_controller::base_row::make_internal(
                            static_cast<int>(EventId), utils::resolve_index_v<TransitionType, TransitionTypes>)};
            }

            template <typename Tags, typename From, typename To, typename TransitionType, transition_kind Kind>
            static constexpr csr::entry<base_controller::base_auto_row>
            make_auto_row(AutomaticTransition<From, To, TransitionType, Kind>)
            {
                static_assert(!std::is_same_v<From, To>,
                              "AutomaticTransition<From, To, ...>: From == To is an infinite loop");
                return {utils::resolve_index_v<From, Tags>,
                        base_controller::base_auto_row::make(utils::resolve_index_v<To, Tags>,
                                                             utils::resolve_index_v<TransitionType, TransitionTypes>,
                                                             Kind)};
            }
        };

        template <typename StateTable, typename TransitionTable>
        struct Tcontroller : controller<Context_, EventType>
        {
        protected:
            static constexpr auto parentTable = StateTable::parentTable();
            static constexpr auto initialStateTable = StateTable::initialStateTable();
            using stateOpsStorage = detail::state_ops_storage<StateTable>;
            static constexpr auto eventRows = TransitionTable::template event_rows<StateTable>();
            static constexpr auto autoRows = TransitionTable::template auto_rows<StateTable>();
            using transitionOpsStorage = detail::transition_ops_storage<TransitionTable>;

            static constexpr auto make_history_table() noexcept
            {
                std::array<int, StateTable::Size> arr{};
                for (auto& v : arr)
                    v = hierarchy::INVALID;
                return arr;
            }

            int path[StateTable::Depth]{};
            std::array<int, StateTable::Size> historyTable{make_history_table()};

        public:
            explicit Tcontroller(Context_ ctx_) :
                controller<Context_, EventType>(ctx_, parentTable, initialStateTable, historyTable, path,
                                               stateOpsStorage::value, eventRows.make_view(), autoRows.make_view(),
                                               transitionOpsStorage::value)
            {
            }


            Tcontroller(const Tcontroller& other) :
                controller<Context_, EventType>(other, span<int>(historyTable), span<int>(path)),
                historyTable(other.historyTable)
            {
            }

            Tcontroller(Tcontroller&& other) noexcept :
                controller<Context_, EventType>(std::move(other), span<int>(historyTable), span<int>(path)),
                historyTable(std::move(other.historyTable))
            {
            }

            Tcontroller& operator=(const Tcontroller& other)
            {
                if (this == &other)
                    return *this;
                controller<Context_, EventType>::operator=(other);
                return *this;
            }

            Tcontroller& operator=(Tcontroller&& other) noexcept
            {
                if (this == &other)
                    return *this;
                controller<Context_, EventType>::operator=(std::move(other));
                return *this;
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
    };
} // namespace hfsm

#endif // HFSM_H