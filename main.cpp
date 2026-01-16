// This is a standalone mock-up for the Midako System Monitor UI.
// It simulates the "Risk" state and "Dependency Blocking" logic visually.

#pragma comment(lib, "ftxui-component.lib")
#pragma comment(lib, "ftxui-dom.lib")
#pragma comment(lib, "ftxui-screen.lib")

#include <chrono>
#include <iomanip>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include <ftxui/component/component.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/component/screen_interactive.hpp>
#include <ftxui/dom/elements.hpp>
#include <ftxui/screen/screen.hpp>

using namespace ftxui;

// --- Mock Data Structures ---

enum class State
{
    Ok,
    Warning,
    Critical,
    Blocked,
    Idle,
    Running,
};

struct ComponentStatus
{
    std::string id;
    std::string name;
    State       state;
    std::string message;
    std::string last_update;
};

struct MidakoTask
{
    std::string              id;
    std::string              name;
    State                    state;    // Idle, Running, Failed, Blocked
    std::vector<std::string> dependencies;
    float                    progress; // 0.0 to 1.0
};

// --- Mock State ---

std::vector<ComponentStatus> system_components = {
    { "storage.m",
        "Storage M: (Cold)",
        State::Warning,
        "Verify Stale (32 Days)",
        "2026-01-16 04:00" },
    { "storage.n",
        "Storage N: (Mirror)",
        State::Ok,
        "Synced",
        "2026-01-16 04:30" },
    { "storage.tape",
        "LTO Drive",
        State::Critical,
        "Device Offline",
        "2026-01-16 22:00" },
    { "dev.git", "Usagi Repo", State::Ok, "Clean", "2026-01-16 22:15" },
    { "net.iis", "IIS Service", State::Idle, "Stopped", "2026-01-16 08:00" },
};

std::vector<MidakoTask> active_tasks = {
    { "task.verify", "Verify M: Integrity", State::Idle, { }, 0.0f },
    { "task.mirror", "Mirror M -> N", State::Ok, { "storage.m" }, 1.0f },
    { "task.tape_backup",
        "Write WIM to Tape",
        State::Blocked,
        { "storage.tape", "storage.n" },
        0.0f },
    { "task.git_push", "Push Upstream", State::Idle, { "dev.git" }, 0.0f }
};

// --- Helper Components ---

// Color mapping for states
Color GetStateColor(State s)
{
    switch(s)
    {
        case State::Ok      : return Color::Green;
        case State::Warning : return Color::Gold1;
        case State::Critical: return Color::Red;
        case State::Blocked : return Color::Grey50;
        case State::Idle    : return Color::Blue;
        default             : return Color::White;
    }
}

std::string GetStateIcon(State s)
{
    switch(s)
    {
        case State::Ok      : return "✔";
        case State::Warning : return "⚠";
        case State::Critical: return "✖";
        case State::Blocked : return "⛔";
        case State::Idle    : return "•";
        default             : return "?";
    }
}

// A "Card" showing the health of a subsystem
Element ComponentCard(const ComponentStatus & comp)
{
    auto status_color = GetStateColor(comp.state);
    return window(text(comp.name) | bold | center,
               vbox({ hbox({ text(GetStateIcon(comp.state)) | bold,
                          text(" "),
                          text(comp.message) }) |
                       color(status_color),
                   separator(),
                   text("Last check: " + comp.last_update) | dim |
                       size(WIDTH, GREATER_THAN, 20) })) |
        size(WIDTH, EQUAL, 35);
}

// A row in the Task List
Element TaskRow(const MidakoTask & t)
{
    // Check dependencies (Mock logic: if dependency is critical, task is
    // blocked)
    std::string dep_text = "";
    if(!t.dependencies.empty())
    {
        dep_text = " [Deps: ";
        for(const auto & d : t.dependencies)
            dep_text += d + " ";
        dep_text += "]";
    }

    auto status_color = GetStateColor(t.state);

    return hbox({ text(GetStateIcon(t.state)) | color(status_color) | bold,
        text(" " + t.name) | flex,
        text(dep_text) | dim | color(Color::Grey46),
        filler(),
        (t.state == State::Running)
            ? gauge(t.progress) | size(WIDTH, EQUAL, 20)
            : text(t.state == State::Blocked ? "BLOCKED" : "") |
                color(Color::Red) });
}

// The header showing global time and engine status
Element Header()
{
    auto now =
        std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm tm_now;
    localtime_s(&tm_now, &now); // Use secure version for MSVC

    std::stringstream ss;
    ss << std::put_time(&tm_now, "%Y-%m-%d %H:%M:%S");

    return hbox({ text("MIDAKO SYSTEM MONITOR") | bold | color(Color::Magenta),
               filler(),
               text("USAGI ENGINE: ONLINE") | color(Color::Green),
               text(" | "),
               text(ss.str()) | bold }) |
        border;
}

int main()
{
    auto screen = ScreenInteractive::Fullscreen();

    // -- Component: Dashboard Tab --
    auto dashboard_renderer = Renderer([&] {
        Elements cards;
        for(const auto & c : system_components)
        {
            cards.push_back(ComponentCard(c));
        }

        // Wrap cards
        return vbox({ text("System Integrity Matrix") | bold | underlined,
            text("Real-time status of hardware and critical services.") | dim,
            separator(),
            flexbox(std::move(cards)) });
    });

    // -- Component: Task Scheduler Tab --
    int  selected_task = 0;
    auto task_list     = Renderer([&] {
        Elements rows;
        for(size_t i = 0; i < active_tasks.size(); ++i)
        {
            auto row = TaskRow(active_tasks[i]);
            if((int)i == selected_task) row = row | inverted;
            rows.push_back(row);
        }
        return vbox({ text("Pipeline Orchestrator") | bold | underlined,
            text(
                "Tasks are dependency-aware. Blocked tasks cannot be forced.") |
                dim,
            separator(),
            vbox(std::move(rows)) | border });
    });

    // -- Component: Risks & Alerts (The "Central Monitor") --
    auto risk_panel = Renderer([&] {
        // Filter for Critical/Warning
        Elements risks;
        for(const auto & c : system_components)
        {
            if(c.state == State::Warning || c.state == State::Critical)
            {
                // Layout changed to reduce crowding:
                // 1. Removed redundant "CRITICAL:" text (icon/color is enough)
                // 2. Moved message to next line with wrapping (paragraph)
                // 3. Added vertical spacing
                risks.push_back(
                    vbox({ hbox({ text(GetStateIcon(c.state)) | bold |
                                   color(GetStateColor(c.state)),
                               text(" " + c.name) | bold }),
                        paragraph(c.message) | dim,
                        text(" ") | size(HEIGHT, EQUAL, 1) }));
            }
        }

        if(risks.empty())
        {
            risks.push_back(
                text("No active risks detected.") | color(Color::Green));
        }

        return window(text("⚠ ACTIVE RISKS"), vbox(std::move(risks)));
    });

    // -- Main Layout Construction --
    int                      tab_index   = 0;
    std::vector<std::string> tab_entries = { "Dashboard", "Scheduler", "Logs" };
    auto                     tab_menu    = Menu(&tab_entries, &tab_index);

    auto main_container =
        Container::Tab({ dashboard_renderer, task_list, Renderer([] {
                            return text("Log view placeholder...");
                        }) },
            &tab_index);

    auto layout = Container::Horizontal({ // Left Sidebar
        Container::Vertical({
            tab_menu,
            Renderer([] { return separator(); }),
            risk_panel // Always show risks in sidebar
        }) | size(WIDTH, EQUAL, 30),

        Renderer([] { return separator(); }),

        // Main Content
        main_container | flex });

    auto final_render = Renderer(layout,
        [&] { return vbox({ Header(), layout->Render() | flex }) | border; });

    // Handle inputs to switch tabs or select tasks
    final_render = CatchEvent(final_render, [&](Event event) {
        if(tab_index == 1)
        { // In Scheduler
            if(event == Event::ArrowDown)
            {
                selected_task = (selected_task + 1) % active_tasks.size();
                return true;
            }
            if(event == Event::ArrowUp)
            {
                selected_task = (selected_task - 1 + active_tasks.size()) %
                    active_tasks.size();
                return true;
            }
        }
        return false;
    });

    screen.Loop(final_render);
    return 0;
}
