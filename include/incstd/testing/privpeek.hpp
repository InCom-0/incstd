#pragma once

// =====================================================================================================================
// incom::standard::testing::peek  -  access ANY member (public / protected / private; data or function) of a class
// =====================================================================================================================
//
// Intended for tests only. Lets a test reach into the internals of a class without friends or #define private public.
//
//      struct Example {
//      private:
//          int         a{};
//          std::string str{};
//          int         someFunc(int left, int right) { return left + right; }
//      };
//
//      INCSTD_PEEK(Example, a)                                // see 'Registration' below
//      INCSTD_PEEK(Example, str)
//      INCSTD_PEEK(Example, someFunc)
//
//      Example exa{13, "mystr"};
//      int &aref = incom::standard::testing::peek<"a">(exa);                   // reference to the actual member
//      int res   = incom::standard::testing::peek<"someFunc">(exa, 13, 7);     // calls the member function -> 20
//
// peek<Name, Sig = void>(object, args...)
//      - Name : string literal naming the member.
//      - Sig  : only needed when 'Name' is overloaded (or is a member function template). It is the function type of
//               the wanted overload, including cv/ref/noexcept qualifiers, e.g. peek<"f", int(int) const>(obj, 1).
//      - 'object' must be an lvalue (a named variable); peeking into a temporary is rejected at compile time because
//        the returned reference (or a returned reference from the called function) could dangle.
//      - Data member     -> returns a reference to it (const-correct, follows the constness of 'object').
//        Function member -> calls it with 'args...' and returns its result.
//        Static member   -> works the same way, 'object' is still required (it only selects the class).
//
// Two interchangeable backends provide the SAME public interface:
//
//   1) Trick backend (C++20, always available)
//        Access checking is waived for the names in an explicit template instantiation, which is the only portable
//        loophole in C++20. INCSTD_PEEK(...) uses it to capture a pointer-to-member in a hidden friend function.
//        This requires every member to be REGISTERED beforehand (see below).
//
//   2) Reflection backend (C++26, P2996)
//        Members are looked up by name using std::meta::access_context::unchecked() and accessed by splicing.
//        No registration is needed, so INCSTD_PEEK(...) and INCSTD_PEEK_OVERLOAD(...) expand to nothing.
//
//   The reflection backend is selected automatically when the compiler and library provide reflection.
//   Define INCSTD_PRIVPEEK_FORCE_TRICK_BACKEND to use the trick backend anyway (e.g. to run the same tests under both
//   backends in CI). INCSTD_PEEK_USES_REFLECTION is defined as 1 or 0 to tell which backend is active.
//
// Registration (needed by the trick backend, harmless with reflection)
//      INCSTD_PEEK(Class, member)                           one name that is NOT overloaded (data, static, function)
//      INCSTD_PEEK_OVERLOAD(Class, name, Signature)         one overload / one function template specialization
//   Rules:
//      - Use at namespace scope, after the class definition, before the first peek<> of that member in the TU.
//        Usually put them in the test .cpp (or in a test-only header).
//      - 'Class' must be a plain name: no commas. Use an alias for e.g. std::map<int, int> (using M =
//      std::map<int,int>)
//      - The registered Class must be the (cv/ref-stripped) static type of the object later given to peek<>().
//        To reach a member of a base class through a derived object, register it with the base and pass the object
//        as a base reference: peek<"x">(static_cast<Base &>(derived)). (Reflection is more lenient and also finds
//        inherited members through the derived type; do not rely on that in portable tests.)
//
// Caveats
//      - Static members are odr-used by peek<>: a 'static const int x = 5;' without an out-of-class definition causes a
//        link error. 'static constexpr' and 'inline static' members are fine.
//      - Constructors, destructors, operators, conversion functions, bit-fields and reference members are not supported
//        (their address cannot be taken / they have no plain name). Unnamed members are not reachable.
//      - Function templates:
//          * Trick backend: only the specializations you register with INCSTD_PEEK_OVERLOAD can be used; the template
//            arguments are deduced from the target Signature, e.g. for 'template<class T> T make()':
//            INCSTD_PEEK_OVERLOAD(Cls, make, double()) then peek<"make", double()>(obj).
//            Template parameters that do not appear in the Signature cannot be deduced this way.
//          * Reflection backend: template arguments are deduced from the call arguments (Signature is only used to
//            choose between several candidates). Forms such as 'make' above, deducible only from the return type,
//            are therefore NOT supported there. Prefer templates whose arguments are deducible from call arguments.
//      - Trick backend relies on 'stateful' friend injection through a deduced return type (the "loophole" technique).
//        It works on current GCC / Clang / MSVC but is formally dubious (see CWG 2118). The test suite of the consumer
//        is the safety net: a broken toolchain shows up as a compile error, not as silent misbehavior.
//        Registering the same member twice in one translation unit is an error. Registrations repeated in several
//        translation units (e.g. through a shared test header) are fine; the generated functions are inline.
//      - Forgetting to register a member under the trick backend produces a compile error at the peek<>() call
//        (typically 'function with deduced return type cannot be used before it is defined').
//      - Peeking bypasses encapsulation; modifying private state can break class invariants. That is on the caller.
//      - Internals live in namespace 'details' rather than an anonymous namespace on purpose: anonymous namespaces in
//        headers make inline function templates refer to per-TU entities, which is an ODR violation.

#include <cstddef>
#include <string_view>
#include <type_traits>
#include <utility>
#include <version>

#if ! defined(INCSTD_PRIVPEEK_FORCE_TRICK_BACKEND) && defined(__cpp_impl_reflection) && defined(__cpp_lib_reflection)
#include <meta>
#define INCSTD_PEEK_USES_REFLECTION 1
#else
#define INCSTD_PEEK_USES_REFLECTION 0
#endif

namespace incom::standard::testing {
namespace details {

// String literal usable as a non-type template parameter (peek<"name">).
template <std::size_t N>
struct fixed_string {
    char value[N]{};

    constexpr fixed_string(const char (&str)[N]) {
        for (std::size_t i = 0; i < N; ++i) { value[i] = str[i]; }
    }

    constexpr std::string_view
    view() const {
        return {value, N - 1};
    }
};

template <class T>
concept peek_target = std::is_class_v<std::remove_cvref_t<T>> || std::is_union_v<std::remove_cvref_t<T>>;

// Applies a member (or static) pointer: data -> reference, function -> call.
template <class Obj, class P, class... Args>
constexpr decltype(auto)
invoke_member([[maybe_unused]] Obj &&obj, P ptr, Args &&...args) {
    if constexpr (std::is_member_function_pointer_v<P>) {
        return (std::forward<Obj>(obj).*ptr)(std::forward<Args>(args)...);
    }
    else if constexpr (std::is_member_object_pointer_v<P>) {
        static_assert(sizeof...(Args) == 0, "peek: arguments given but the member is a data member");
        return (std::forward<Obj>(obj).*ptr);
    }
    else if constexpr (std::is_pointer_v<P> && std::is_function_v<std::remove_pointer_t<P>>) {
        return ptr(std::forward<Args>(args)...); // static member function
    }
    else {
        static_assert(sizeof...(Args) == 0, "peek: arguments given but the member is a data member");
        return (*ptr); // static data member
    }
}

// Picks one overload / function template specialization by its function type (member or static).
// Called inside explicit instantiation declarations (see INCSTD_PEEK_OVERLOAD).
template <class C, class Sig>
constexpr Sig C::*
select_overload(Sig C::*ptr) {
    return ptr;
}

template <class C, class Sig>
constexpr Sig *
select_overload(Sig *ptr) {
    return ptr;
}

#if INCSTD_PEEK_USES_REFLECTION

// ---------------------------------------------------------------------------------------------------------------------
// Reflection backend
// ---------------------------------------------------------------------------------------------------------------------

struct member_lookup {
    std::meta::info member;
    int             status; // 0 = found, 1 = not found, 2 = ambiguous
};

// Finds the member called 'name' in 'type' (then in its bases). 'sig' == ^^void means 'no signature given'.
consteval member_lookup
find_member(std::meta::info type, std::string_view name, std::meta::info sig) {
    const auto ctx = std::meta::access_context::unchecked();

    std::size_t     anyN = 0, exactN = 0, tmplN = 0;
    std::meta::info any{}, exact{}, tmpl{};

    for (std::meta::info m : std::meta::members_of(type, ctx)) {
        if (! (std::meta::is_nonstatic_data_member(m) || std::meta::is_variable(m) || std::meta::is_function(m) ||
               std::meta::is_function_template(m))) {
            continue;
        }
        if (! std::meta::has_identifier(m) || std::meta::identifier_of(m) != name) { continue; }

        ++anyN;
        any = m;
        if (std::meta::is_function_template(m)) {
            ++tmplN;
            tmpl = m;
        }
        else if (std::meta::is_function(m) && std::meta::type_of(m) == sig) {
            ++exactN;
            exact = m;
        }
    }

    if (sig == ^^void) {
        if (anyN == 1) { return {any, 0}; }
        if (anyN > 1) { return {{}, 2}; }
    }
    else {
        // A non-template function with exactly this type wins over templates (same as overload resolution does).
        if (exactN == 1) { return {exact, 0}; }
        if (exactN > 1) { return {{}, 2}; }
        if (tmplN == 1) { return {tmpl, 0}; }
        if (tmplN > 1) { return {{}, 2}; }
    }

    for (std::meta::info base : std::meta::bases_of(type, ctx)) {
        member_lookup res = find_member(std::meta::type_of(base), name, sig);
        if (res.status != 1) { return res; }
    }
    return {{}, 1};
}

template <class C, fixed_string Name, class Sig, class Obj, class... Args>
constexpr decltype(auto)
peek_impl([[maybe_unused]] Obj &&obj, Args &&...args) {
    constexpr member_lookup found = find_member(^^C, Name.view(), ^^Sig);
    static_assert(found.status != 1, "peek: no such member (or no member of that name has the given signature)");
    static_assert(found.status != 2,
                  "peek: member name is ambiguous; specify the signature, e.g. peek<\"name\", int(int)>(...)");

    if constexpr (found.status == 0) {
        constexpr std::meta::info m = found.member;
        if constexpr (std::meta::is_function_template(m)) {
            return std::forward<Obj>(obj).template[:m:](std::forward<Args>(args)...);
        }
        else if constexpr (std::meta::is_static_member(m)) {
            // Static members do not involve the object at all.
            if constexpr (std::meta::is_function(m)) { return [:m:](std::forward<Args>(args)...); }
            else {
                static_assert(sizeof...(Args) == 0, "peek: arguments given but the member is a data member");
                return ([:m:]);
            }
        }
        else if constexpr (std::meta::is_function(m)) {
            return std::forward<Obj>(obj).[:m:](std::forward<Args>(args)...);
        }
        else {
            static_assert(sizeof...(Args) == 0, "peek: arguments given but the member is a data member");
            return (std::forward<Obj>(obj).[:m:]);
        }
    }
}

#else

// ---------------------------------------------------------------------------------------------------------------------
// Trick backend
// ---------------------------------------------------------------------------------------------------------------------

#if defined(__GNUC__) && ! defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnon-template-friend"
#endif

// Identifies one registered member. Declares (but does not define) a hidden friend, found later by ADL.
template <class C, fixed_string Name, class Sig>
struct key {
    friend constexpr auto incstd_peek_lookup(key);
};

#if defined(__GNUC__) && ! defined(__clang__)
#pragma GCC diagnostic pop
#endif

// Defines the friend declared in 'key'. Explicitly instantiating this template (which is where the access checks on
// 'Ptr' are waived) is what registers a member.
template <class Key, auto Ptr>
struct filler {
    friend constexpr auto
    incstd_peek_lookup(Key) {
        return Ptr;
    }
};

template <class C, fixed_string Name, class Sig, class Obj, class... Args>
constexpr decltype(auto)
peek_impl(Obj &&obj, Args &&...args) {
    // Unqualified on purpose: the hidden friend is only reachable through ADL on 'key'.
    constexpr auto ptr = incstd_peek_lookup(key<C, Name, Sig>{});
    return invoke_member(std::forward<Obj>(obj), ptr, std::forward<Args>(args)...);
}

#endif
} // namespace details

// Access any member of the class of 'obj' by name. See the overview at the top of this file.
template <details::fixed_string Name, class Sig = void, class Obj, class... Args>
requires details::peek_target<Obj>
constexpr decltype(auto)
peek(Obj &&obj, Args &&...args) {
    static_assert(std::is_lvalue_reference_v<Obj>,
                  "peek: cannot peek into a temporary (rvalue) object; the result could dangle. "
                  "Store the object in a named variable first and pass that.");
    return details::peek_impl<std::remove_cvref_t<Obj>, Name, Sig>(std::forward<Obj>(obj), std::forward<Args>(args)...);
}

} // namespace incom::standard::testing


// ---------------------------------------------------------------------------------------------------------------------
// Registration macros
// ---------------------------------------------------------------------------------------------------------------------

#if INCSTD_PEEK_USES_REFLECTION

#define INCSTD_PEEK(...)
#define INCSTD_PEEK_OVERLOAD(...)

#else

// Registers ONE member 'Class::name' so that peek<"name">(object) can reach it (needed by the C++20 backend, expands
// to nothing when reflection is used). Works for data members, static members and NON-overloaded member functions,
// regardless of their access level. Use at namespace scope, after the class definition, once per member.
//      INCSTD_PEEK(Example, a)
//      INCSTD_PEEK(Example, someFunc)
// 'Class' must not contain commas (use an alias). For overloaded names / function templates use INCSTD_PEEK_OVERLOAD.
#define INCSTD_PEEK(Class, name)                                                                                       \
    template struct ::incom::standard::testing::details::filler<                                                       \
        ::incom::standard::testing::details::key<Class, #name, void>, &Class::name>;

// Registers ONE overload (or one specialization of a member function template) of 'Class::name', selected by its
// function type, including cv/ref/noexcept qualifiers. Static member functions use the plain function type.
// Usable afterwards as peek<"name", Signature>(object, args...).
//      INCSTD_PEEK_OVERLOAD(Example, someFunc, int(int, int))
//      INCSTD_PEEK_OVERLOAD(Example, size, std::size_t() const)
//      INCSTD_PEEK_OVERLOAD(Example, make, double())            // template<class T> T make(), T deduced as double
// Expands to nothing when reflection is used.
#define INCSTD_PEEK_OVERLOAD(Class, name, ...)                                                                         \
    template struct ::incom::standard::testing::details::filler<                                                       \
        ::incom::standard::testing::details::key<Class, #name, __VA_ARGS__>,                                           \
        ::incom::standard::testing::details::select_overload<Class, __VA_ARGS__>(&Class::name)>;

#endif
