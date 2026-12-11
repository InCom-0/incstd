#include <gtest/gtest.h>

#include <incstd/core/combinators.hpp>

namespace combinators = incom::standard::combinators;

void const *other_b_address();
void const *other_plus_address();
void const *other_nth_address();

TEST(Combinators, InlineAcrossTranslationUnits) {
    EXPECT_EQ(&combinators::_b, other_b_address());
    EXPECT_EQ(&combinators::_plus_, other_plus_address());
    EXPECT_EQ(&combinators::_nth<0>, other_nth_address());

    auto const composed = combinators::_b([](int x) { return x * 2; }, [](int x) { return x + 1; });
    EXPECT_EQ(composed(3), 8);
    EXPECT_EQ(combinators::_plus_(2, 3), 5);
}
