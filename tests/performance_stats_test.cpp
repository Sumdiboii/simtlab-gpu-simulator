#include <simtlab/performance_stats.hpp>

#include <type_traits>

using namespace simtlab;

static_assert(std::is_default_constructible_v<PerformanceStats>);
static_assert(std::is_copy_constructible_v<PerformanceStats>);
static_assert(std::is_copy_assignable_v<PerformanceStats>);
static_assert(std::is_move_constructible_v<PerformanceStats>);
static_assert(std::is_move_assignable_v<PerformanceStats>);
static_assert(std::is_empty_v<PerformanceStats>);

int main()
{
    PerformanceStats defaultConstructed{};
    const PerformanceStats copied = defaultConstructed;
    PerformanceStats assigned{};
    assigned = copied;
    (void)assigned;
    return 0;
}
