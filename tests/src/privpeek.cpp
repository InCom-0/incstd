#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <type_traits>
#include <utility>

#include <incstd/testing/privpeek.hpp>

using incom::standard::testing::peek;

namespace {

class Base {
public:
    int baseSecretValue() const { return baseSecret_; }

private:
    int baseSecret_ = 5;
};

class Widget : public Base {
public:
    Widget(int a, std::string str) : a_(a), str_(std::move(str)) {}

    int         aValue() const { return a_; }
    static int  counterValue() { return counter_; }
    std::string strValue() const { return str_; }

protected:
    int protectedValue_ = 7;

private:
    int         a_;
    std::string str_;
    int         factor_ = 3;

    inline static int counter_ = 0;

    int  add(int left, int right) { return left + right; }
    int  total() const { return a_ + factor_; }
    void bump() { ++a_; }
    int &aRef() { return a_; }
    int  consume(std::unique_ptr<int> p) { return *p + a_; }

    int         over(int x) { return x; }
    int         over(int x) const { return -x; }
    std::string over(std::string const &s) { return s + "!"; }

    static int twice(int x) { return 2 * x; }
    static int sover(int x) { return x + 1; }
    static double sover(double x) { return x + 0.5; }

    template <class T>
    T scale(T v) {
        return v * factor_;
    }
};

class Derived : public Base {
public:
    int ownValue() const { return own_; }

private:
    int own_ = 9;
};

} // namespace

// Registrations (no-ops when the reflection backend is active)
INCSTD_PEEK(Base, baseSecret_)

INCSTD_PEEK(Widget, protectedValue_)
INCSTD_PEEK(Widget, a_)
INCSTD_PEEK(Widget, str_)
INCSTD_PEEK(Widget, factor_)
INCSTD_PEEK(Widget, counter_)
INCSTD_PEEK(Widget, add)
INCSTD_PEEK(Widget, total)
INCSTD_PEEK(Widget, bump)
INCSTD_PEEK(Widget, aRef)
INCSTD_PEEK(Widget, consume)
INCSTD_PEEK(Widget, twice)
INCSTD_PEEK_OVERLOAD(Widget, over, int(int))
INCSTD_PEEK_OVERLOAD(Widget, over, int(int) const)
INCSTD_PEEK_OVERLOAD(Widget, over, std::string(std::string const &))
INCSTD_PEEK_OVERLOAD(Widget, sover, int(int))
INCSTD_PEEK_OVERLOAD(Widget, sover, double(double))
INCSTD_PEEK_OVERLOAD(Widget, scale, int(int))
INCSTD_PEEK_OVERLOAD(Widget, scale, double(double))

INCSTD_PEEK(Derived, own_)

TEST(PrivPeekData, ReferenceAliasesTheRealMember) {
    Widget w{13, "mystr"};
    auto  &aref = peek<"a_">(w);
    EXPECT_EQ(aref, 13);
    aref = 99;
    EXPECT_EQ(w.aValue(), 99);
}

TEST(PrivPeekData, RepeatedPeeksYieldTheSameObject) {
    Widget w{1, "x"};
    EXPECT_EQ(&peek<"a_">(w), &peek<"a_">(w));
}

TEST(PrivPeekData, ConstnessFollowsTheObject) {
    Widget       w{1, "x"};
    Widget const cw{1, "x"};
    static_assert(std::is_same_v<decltype(peek<"a_">(w)), int &>);
    static_assert(std::is_same_v<decltype(peek<"a_">(cw)), int const &>);
    EXPECT_EQ(peek<"a_">(cw), 1);
}

TEST(PrivPeekData, NonTrivialMemberTypes) {
    Widget w{1, "mystr"};
    EXPECT_EQ(peek<"str_">(w), "mystr");
    peek<"str_">(w) += "_changed";
    EXPECT_EQ(w.strValue(), "mystr_changed");
}

TEST(PrivPeekData, ProtectedMember) {
    Widget w{1, "x"};
    EXPECT_EQ(peek<"protectedValue_">(w), 7);
}

TEST(PrivPeekFunctions, CallWithArguments) {
    Widget w{13, "x"};
    EXPECT_EQ(peek<"add">(w, 13, 7), 20);
}

TEST(PrivPeekFunctions, ConstFunctionOnConstObject) {
    Widget const w{10, "x"};
    EXPECT_EQ(peek<"total">(w), 13);
}

TEST(PrivPeekFunctions, VoidFunctionMutatesTheObject) {
    Widget w{1, "x"};
    peek<"bump">(w);
    peek<"bump">(w);
    EXPECT_EQ(w.aValue(), 3);
}

TEST(PrivPeekFunctions, ReferenceReturnIsPreserved) {
    Widget w{1, "x"};
    static_assert(std::is_same_v<decltype(peek<"aRef">(w)), int &>);
    peek<"aRef">(w) = 42;
    EXPECT_EQ(w.aValue(), 42);
}

TEST(PrivPeekFunctions, MoveOnlyArgumentsAreForwarded) {
    Widget w{10, "x"};
    EXPECT_EQ(peek<"consume">(w, std::make_unique<int>(5)), 15);
}

TEST(PrivPeekOverloads, SelectedByFunctionType) {
    Widget w{1, "x"};
    EXPECT_EQ((peek<"over", int(int)>(w, 4)), 4);
    EXPECT_EQ((peek<"over", std::string(std::string const &)>(w, std::string{"hi"})), "hi!");
}

TEST(PrivPeekOverloads, ConstQualifiedOverloadIsDistinct) {
    Widget w{1, "x"};
    EXPECT_EQ((peek<"over", int(int) const>(w, 4)), -4);
    EXPECT_EQ((peek<"over", int(int)>(w, 4)), 4);
}

TEST(PrivPeekStatics, PrivateStaticData) {
    Widget w{1, "x"};
    peek<"counter_">(w) = 0;
    ++peek<"counter_">(w);
    ++peek<"counter_">(w);
    EXPECT_EQ(Widget::counterValue(), 2);
    EXPECT_EQ(&peek<"counter_">(w), &peek<"counter_">(w));
}

TEST(PrivPeekStatics, PrivateStaticFunction) {
    Widget w{1, "x"};
    EXPECT_EQ(peek<"twice">(w, 4), 8);
}

TEST(PrivPeekStatics, StaticOverloadsSelectedByFunctionType) {
    Widget w{1, "x"};
    EXPECT_EQ((peek<"sover", int(int)>(w, 1)), 2);
    EXPECT_DOUBLE_EQ((peek<"sover", double(double)>(w, 1.0)), 1.5);
}

TEST(PrivPeekTemplates, RegisteredSpecializations) {
    Widget w{1, "x"};
    EXPECT_EQ((peek<"scale", int(int)>(w, 5)), 15);
    EXPECT_DOUBLE_EQ((peek<"scale", double(double)>(w, 1.5)), 4.5);
}

TEST(PrivPeekInheritance, BaseMemberThroughBaseReference) {
    Derived d;
    EXPECT_EQ(peek<"baseSecret_">(static_cast<Base &>(d)), 5);
    peek<"baseSecret_">(static_cast<Base &>(d)) = 6;
    EXPECT_EQ(d.baseSecretValue(), 6);
}

TEST(PrivPeekInheritance, DerivedOwnMember) {
    Derived d;
    EXPECT_EQ(peek<"own_">(d), 9);
}
