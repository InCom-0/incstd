#pragma once

#include <functional>

namespace incom::standard::testing::privpeek {

template <typename C, typename T>
struct MemberWrapper {
    using type = T(C::*);
};

template <class C, class R, typename... Args>
struct FunctionWrapper {
    using type = R (C::*)(Args...);
};

template <class C, class R, typename... Args>
struct ConstFunctionWrapper {
    using type = R (C::*)(Args...) const;
};

template <class Tag, class T>
struct Proxy {
    static typename T::type value;
};

template <class Tag, class T>
typename T::type Proxy<Tag, T>::value;

template <class T, typename T::type AccessPointer>
class MakeProxy {
    struct Setter {
        Setter() { Proxy<T, T>::value = AccessPointer; }
    };
    static Setter instance;
};

template <class T, typename T::type AccessPointer>
typename MakeProxy<T, AccessPointer>::Setter MakeProxy<T, AccessPointer>::instance;

template <typename Sig, class Instance, typename... Args>
auto
callFunction(Instance &instance, Args &&...args) {
    return (instance.*(Proxy<Sig, Sig>::value))(std::forward<Args>(args)...);
}

template <typename Sig, class Instance>
auto
accessMember(Instance &instance) {
    return std::ref(instance.*(Proxy<Sig, Sig>::value));
}
} // namespace incom::standard::testing::privpeek


#define _INCSTD_PPEEK_FUNC_HELPER(...) incom::standard::testing::privpeek::FunctionWrapper<__VA_ARGS__>

#define _INCSTD_PPEEK_CONST_FUNC_HELPER(...) incom::standard::testing::privpeek::ConstFunctionWrapper<__VA_ARGS__>

#define INCSTD_PPEEK_FUNCTION(accessor_name, base, method, ...)                                                        \
    struct accessor_name : _INCSTD_PPEEK_FUNCTION_HELPER(base, __VA_ARGS__) {};                                        \
    template class incom::standard::testing::privpeek::MakeProxy<accessor_name, &base::method>;

#define INCSTD_PPEEK_CONST_FUNCTION(accessor_name, base, method, ...)                                                  \
    struct accessor_name : _INCSTD_PPEEK_CONST_FUNC_HELPER(base, __VA_ARGS__) {};                                      \
    template class incom::standard::testing::privpeek::MakeProxy<accessor_name, &base::method>;

#define INCSTD_PPEEK_MEMBER(accessor_name, base, member, ret_type)                                                     \
    struct accessor_name : incom::standard::testing::privpeek::MemberWrapper<base, ret_type> {};                       \
    template class incom::standard::testing::privpeek::MakeProxy<accessor_name, &base::member>;