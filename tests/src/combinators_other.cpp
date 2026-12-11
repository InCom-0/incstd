#include <incstd/core/combinators.hpp>

namespace combinators = incom::standard::combinators;

void const *other_b_address() { return &combinators::_b; }
void const *other_plus_address() { return &combinators::_plus_; }
void const *other_nth_address() { return &combinators::_nth<0>; }
