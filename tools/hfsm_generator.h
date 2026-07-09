//   _   _  _____  ____   __  __
//  | | | ||  ___|/ ___| |  \/  |
//  | |_| || |_   \___ \ | |\/| |
//  |  _  ||  _|   ___) || |  | |
//  |_| |_||_|    |____/ |_|  |_|
//
//  HFSM — PlantUML diagram generator (dev-time tooling).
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

#ifndef HFSM_GENERATOR_H
#define HFSM_GENERATOR_H

// Optional, dev-time-only PlantUML exporter for an HFSM definition.
//
// It is driven entirely by the compile-time metadata that the machine already
// carries: the state hierarchy from a StateTable (Machine::Root) and the
// transition list from a TransitionTable (Machine::Transitions). State names come
// from hfsm_annotations (nameof); event-enum names from magic_enum.

#include "hfsm.h"
#include "hfsm_annotations.h"

#include <array>
#include <functional>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#include "third_party/magic_enum/magic_enum.hpp"

namespace hfsm::diagram
{
    namespace detail
    {
        template <typename Meta>
        std::string event_name()
        {
            if constexpr (Meta::has_event)
            {
                using ET = std::decay_t<decltype(Meta::eventId)>;
                if constexpr (std::is_enum_v<ET>)
                    return std::string{magic_enum::enum_name(Meta::eventId)};
                else
                    return std::to_string(static_cast<long long>(Meta::eventId));
            }
            else
            {
                return {};
            }
        }

        // A transition type "has" a guard/action if it defines the corresponding static
        // member. Transition types are duck-typed (no common base), so plain existence
        // detection is exactly the right signal for whether to emit the label segment.
        template <typename T, typename = void>
        struct has_guard_member : std::false_type
        {
        };
        template <typename T>
        struct has_guard_member<T, std::void_t<decltype(&T::on_guard)>> : std::true_type
        {
        };

        template <typename T, typename = void>
        struct has_action_member : std::false_type
        {
        };
        template <typename T>
        struct has_action_member<T, std::void_t<decltype(&T::on_action)>> : std::true_type
        {
        };

        template <typename TT>
        constexpr bool has_guard()
        {
            return has_guard_member<TT>::value;
        }

        template <typename TT>
        constexpr bool has_action()
        {
            return has_action_member<TT>::value;
        }

        // Optional labels from hfsm_annotations.h (or any sibling constexpr member of the
        // same name). Detected with SFINAE so the generator never depends on the annotations.
        template <typename T, typename = void>
        struct has_action_label : std::false_type
        {
        };
        template <typename T>
        struct has_action_label<T, std::void_t<decltype(T::action_label)>> : std::true_type
        {
        };

        template <typename T, typename = void>
        struct has_guard_label : std::false_type
        {
        };
        template <typename T>
        struct has_guard_label<T, std::void_t<decltype(T::guard_label)>> : std::true_type
        {
        };

        template <typename TT>
        std::string action_text()
        {
            if constexpr (has_action_label<TT>::value)
                return std::string{std::string_view{TT::action_label}};
            else
                return "Action";
        }

        template <typename TT>
        std::string guard_text()
        {
            if constexpr (has_guard_label<TT>::value)
                return std::string{std::string_view{TT::guard_label}};
            else
                return "Guard";
        }

        struct edge
        {
            int from = hierarchy::INVALID;
            int to = hierarchy::INVALID;
            std::string event;
            std::string guard;
            std::string action;
            transition_kind kind = transition_kind::normal;
            bool internal = false;
            bool automatic = false;
        };

        template <typename StateTable, typename Meta>
        edge make_edge()
        {
            edge e;
            e.from = StateTable::template index_of_v<typename Meta::FromState>;
            e.to = StateTable::template index_of_v<typename Meta::ToState>;
            e.kind = Meta::kind;
            e.internal = Meta::internal;
            e.automatic = Meta::automatic;

            using TT = typename Meta::transition_type;
            e.event = event_name<Meta>();
            if (has_guard<TT>())
                e.guard = guard_text<TT>();
            if (has_action<TT>())
                e.action = action_text<TT>();
            return e;
        }

        inline std::string uml_label(const edge& e)
        {
            std::string label = e.event;
            if (!e.guard.empty())
            {
                if (!label.empty())
                    label += " ";
                label += "[" + e.guard + "]";
            }
            if (!e.action.empty())
                label += "/" + e.action;
            return label;
        }

        template <typename StateTable, typename... Metas>
        std::vector<edge> collect_edges(utils::list<Metas...>)
        {
            std::vector<edge> edges;
            edges.reserve(sizeof...(Metas));
            (edges.push_back(make_edge<StateTable, Metas>()), ...);
            return edges;
        }

        inline std::string history_suffix(transition_kind kind)
        {
            switch (kind)
            {
            case transition_kind::shallow:
                return "[H]";
            case transition_kind::deep:
                return "[H*]";
            default:
                return {};
            }
        }
    } // namespace detail

    // Emits a PlantUML state diagram for the machine described by StateTable + TransitionTable.
    template <typename StateTable, typename TransitionTable>
    std::string to_plantuml(std::string_view title = {})
    {
        constexpr int size = StateTable::Size;
        const auto names = ::hfsm::annotations::get_names<StateTable>();
        constexpr auto parent = StateTable::parentTable();
        constexpr auto initial = StateTable::initialStateTable();

        // children[i] = states whose parent is i, in declaration order.
        std::vector<std::vector<int>> children(size);
        std::vector<int> roots;
        for (int i = 0; i < size; ++i)
        {
            if (parent[i] == hierarchy::TOP_MOST_PARENT)
                roots.push_back(i);
            else
                children[parent[i]].push_back(i);
        }

        std::ostringstream out;
        out << "@startuml\n";
        if (!title.empty())
            out << "title " << title << "\n";

        // index 0 is the controller's starting state.
        if (size > 0)
            out << "[*] --> " << names[0] << "\n";

        std::function<void(int, const std::string&)> emit_state = [&](int i, const std::string& indent)
        {
            const bool composite = initial[i] != hierarchy::INVALID || !children[i].empty();
            if (composite)
            {
                out << indent << "state " << names[i] << " {\n";
                const std::string inner = indent + "    ";
                if (initial[i] != hierarchy::INVALID)
                    out << inner << "[*] --> " << names[initial[i]] << "\n";
                for (int c : children[i])
                    emit_state(c, inner);
                out << indent << "}\n";
            }
            else
            {
                out << indent << "state " << names[i] << "\n";
            }
        };
        for (int r : roots)
            emit_state(r, "");

        const auto edges = detail::collect_edges<StateTable>(typename TransitionTable::metas{});
        for (const auto& e : edges)
        {
            const std::string label = detail::uml_label(e);
            if (e.internal)
            {
                out << names[e.from] << " --> " << names[e.from] << ": " << label << "   (internal)\n";
            }
            else
            {
                out << names[e.from] << " --> " << names[e.to] << detail::history_suffix(e.kind);
                if (!label.empty())
                    out << " : " << label;
                out << "\n";
            }
        }

        out << "@enduml\n";
        return out.str();
    }

    // Emits a YAML description of the machine — an intermediate format intended for
    // consumption by external tools (e.g. a Python script that renders PlantUML or SCXML).
    //
    // Schema:
    //   name: <title>           # optional
    //   states:
    //     - name: Root
    //       initial: A          # only for composite states
    //       states:           # only for composite states
    //         - name: A
    //         - name: B
    //   transitions:
    //     - from: A
    //       to: B
    //       event: EVT_GO       # omitted for automatic transitions
    //       automatic: true     # omitted for event-driven transitions
    //       internal: true      # omitted when false
    //       kind: shallow       # omitted for normal; "shallow" or "deep" for history
    //       guard: IsReady      # omitted when no guard override
    //       action: StartMotor  # omitted when no action override
    template <typename StateTable, typename TransitionTable>
    std::string to_yaml(std::string_view name = {})
    {
        constexpr int size = StateTable::Size;
        const auto names = ::hfsm::annotations::get_names<StateTable>();
        constexpr auto parent  = StateTable::parentTable();
        constexpr auto initial = StateTable::initialStateTable();

        std::vector<std::vector<int>> children(size);
        std::vector<int> roots;
        for (int i = 0; i < size; ++i)
        {
            if (parent[i] == hierarchy::TOP_MOST_PARENT)
                roots.push_back(i);
            else
                children[parent[i]].push_back(i);
        }

        std::ostringstream out;

        if (!name.empty())
            out << "name: " << name << "\n";

        out << "states:\n";

        std::function<void(int, std::string_view)> emit_state = [&](int i, std::string_view indent)
        {
            out << indent << "- name: " << names[i] << "\n";
            const std::string inner{indent};
            if (initial[i] != hierarchy::INVALID)
                out << inner << "  initial: " << names[initial[i]] << "\n";
            if (!children[i].empty())
            {
                out << inner << "  states:\n";
                const std::string child_indent = inner + "    ";
                for (int c : children[i])
                    emit_state(c, child_indent);
            }
        };

        for (int r : roots)
            emit_state(r, "  ");

        const auto edges = detail::collect_edges<StateTable>(typename TransitionTable::metas{});
        if (!edges.empty())
        {
            out << "transitions:\n";
            for (const auto& e : edges)
            {
                out << "  - from: " << names[e.from] << "\n";
                out << "    to: "   << names[e.to]   << "\n";
                if (e.automatic)
                    out << "    automatic: true\n";
                else if (!e.event.empty())
                    out << "    event: " << e.event << "\n";
                if (e.internal)
                    out << "    internal: true\n";
                if (e.kind == transition_kind::shallow)
                    out << "    kind: shallow\n";
                else if (e.kind == transition_kind::deep)
                    out << "    kind: deep\n";
                if (!e.guard.empty())
                    out << "    guard: "  << e.guard  << "\n";
                if (!e.action.empty())
                    out << "    action: " << e.action << "\n";
            }
        }

        return out.str();
    }
} // namespace hfsm::diagram

#endif // HFSM_GENERATOR_H