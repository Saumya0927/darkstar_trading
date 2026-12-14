#pragma once

#include "darkstar/platform/Endpoint.h"
#include "darkstar/platform/Machine.h"
#include "darkstar/platform/Program.h"
#include "darkstar/platform/Step.h"

#include <memory>
#include <string_view>
#include <utility>
#include <vector>

namespace darkstar::platform {

namespace detail {

class Slot {
public:
    Slot() = default;
    Slot(const Slot&) = delete;
    Slot& operator=(const Slot&) = delete;
    virtual ~Slot() = default;
    virtual StepResult step() = 0;
    virtual const void* address() const noexcept = 0;
};

template <Component C>
class SlotOf final : public Slot {
public:
    template <class... Args>
    explicit SlotOf(Args&&... args) : component{std::forward<Args>(args)...} {}
    StepResult step() override { return component.step(); }
    const void* address() const noexcept override { return &component; }

    C component;
};

// The component's type name without its namespaces, for reports: "Spinner".
template <class T>
constexpr std::string_view type_name() {
    std::string_view name = __PRETTY_FUNCTION__;
    name.remove_prefix(name.find("T = ") + 4);
    name = name.substr(0, name.rfind(']'));
    name = name.substr(0, name.find('<'));
    const std::size_t colons = name.rfind("::");
    return colons == std::string_view::npos ? name : name.substr(colons + 2);
}

}  // namespace detail

// One simulated program's components. Made by World::start; the world runs them.
class Runner {
public:
    explicit Runner(Machine&) {}  // the simulated program is bound to its machine by the World
    Runner(const Runner&) = delete;
    Runner& operator=(const Runner&) = delete;
    ~Runner();

    template <Component C, class... Args>
    C& emplace(Placement placement, int core, Args&&... args) {
        auto slot = std::make_unique<detail::SlotOf<C>>(std::forward<Args>(args)...);
        C& component = slot->component;
        add(placement, core, std::move(slot), detail::type_name<C>());
        return component;
    }

    template <Component C>
    void wake_on(C& component, WakeId handle) {
        register_wake(&component, handle);
    }

    Program& program() noexcept { return program_; }
    int run();  // the world runs simulated programs; calling this is a mistake

private:
    void add(Placement placement, int core, std::unique_ptr<detail::Slot> slot, std::string_view type);
    void register_wake(const void* component, WakeId handle);

    Program program_;
    std::vector<std::unique_ptr<detail::Slot>> slots_;
};

}  // namespace darkstar::platform
