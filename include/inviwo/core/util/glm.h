/*********************************************************************************
 *
 * Inviwo - Interactive Visualization Workshop
 *
 * Copyright (c) 2012-2026 Inviwo Foundation
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *
 * 1. Redistributions of source code must retain the above copyright notice, this
 * list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright notice,
 * this list of conditions and the following disclaimer in the documentation
 * and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
 * WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 * DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS BE LIABLE FOR
 * ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
 * (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
 * LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
 * ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
 * SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 *
 *********************************************************************************/

#pragma once

#include <inviwo/core/common/inviwocoredefine.h>
#include <inviwo/core/util/glmvec.h>
#include <inviwo/core/util/glmmat.h>
#include <inviwo/core/util/glmutils.h>
#include <inviwo/core/util/glmcomp.h>
#include <inviwo/core/util/glmconvert.h>
#include <inviwo/core/util/glmmatext.h>
#include <inviwo/core/util/glmfmt.h>

#include <warn/push>
#include <warn/ignore/all>

#include <glm/glm.hpp>

#include <glm/gtc/matrix_inverse.hpp>
#include <glm/gtc/type_precision.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <glm/gtx/compatibility.hpp>
#include <glm/gtx/component_wise.hpp>
#include <glm/gtx/hash.hpp>
#include <glm/gtx/matrix_operation.hpp>
#include <glm/gtx/rotate_vector.hpp>
#include <glm/gtx/string_cast.hpp>
#include <glm/gtx/transform.hpp>
#include <glm/gtx/scalar_relational.hpp>
#include <glm/gtx/scalar_multiplication.hpp>
#include <glm/gtx/norm.hpp>

#include <glm/ext/scalar_relational.hpp>
#include <glm/ext/vector_relational.hpp>
#include <glm/ext/matrix_relational.hpp>

#include <warn/pop>

#include <limits>
#include <type_traits>
#include <utility>

namespace inviwo {

using glm::quat;

namespace util {

template <typename T>
bool isfinite(const T& v) {
    return std::isfinite(v);
}

template <glm::length_t L, typename T, glm::qualifier Q>
glm::vec<L, bool, Q> isfinite(const glm::vec<L, T, Q>& x) {
    return glm::isfinite(x);
}

template <typename T>
bool isnan(const T& v) {
    return std::isnan(v);
}

template <glm::length_t L, typename T, glm::qualifier Q>
glm::vec<L, bool, Q> isnan(const glm::vec<L, T, Q>& x) {
    return glm::isnan(x);
}

template <class U, class T, class BinaryOperation>
U accumulate(T x, U init, BinaryOperation op) {
    init = op(init, x);
    return init;
}

template <glm::length_t L, class U, glm::qualifier Q,
          template <glm::length_t, typename, glm::qualifier> class vecType, class BinaryOperation>
U accumulate(const vecType<L, U, Q>& x, U init, BinaryOperation op)
    requires(util::rank<vecType<L, U, Q>>::value == 1)
{
    for (glm::length_t i = 0; i < L; ++i) init = op(init, x[i]);
    return init;
}

template <glm::length_t C, glm::length_t R, class U, glm::qualifier Q,
          template <glm::length_t, glm::length_t, typename, glm::qualifier> class vecType,
          class BinaryOperation>
U accumulate(const vecType<C, R, U, Q>& x, U init, BinaryOperation op)
    requires(util::rank<vecType<C, R, U, Q>>::value == 2)
{
    for (size_t i = 0; i < C; ++i) {
        for (size_t j = 0; j < R; ++j) init = op(init, x[i][j]);
    }

    return init;
}

}  // namespace util

template <unsigned int N, typename T>
Matrix<N, T> MatrixInvert(const Matrix<N, T>& m) {
    return glm::inverse(m);
}
template <typename T>
Matrix<4, T> MatrixInvert(const glm::tmat4x4<T, glm::defaultp>& m) {
    return glm::inverse(m);
}
template <typename T>
Matrix<3, T> MatrixInvert(const glm::tmat3x3<T, glm::defaultp>& m) {
    return glm::inverse(m);
}
template <typename T>
Matrix<2, T> MatrixInvert(const glm::tmat2x2<T, glm::defaultp>& m) {
    return glm::inverse(m);
}

namespace util {

// Type1 and and Type2 models glm vec 2 types.
template <typename Type1, typename Type2>
Type1 invertY(Type1 vec, Type2 dim) {
    using T = Type1::value_type;
    return Type1(vec.x, static_cast<T>(dim.y) - 1 - vec.y);
}

template <typename T>
inline bool all(const T& t) {
    return glm::all(t);
}

template <>
inline bool all(const bool& t) {
    return t;
}

template <typename T>
inline bool any(const T& t) {
    return glm::any(t);
}

template <>
inline bool any(const bool& t) {
    return t;
}

namespace detail {

template <typename T>
struct epsilon {
    static T value() { return std::numeric_limits<T>::epsilon(); }
};

template <glm::length_t L, typename T, glm::qualifier Q>
struct epsilon<glm::vec<L, T, Q>> {
    static glm::vec<L, T, Q> value() { return glm::vec<L, T, Q>{epsilon<T>::value()}; }
};

template <glm::length_t C, glm::length_t R, typename T, glm::qualifier Q>
struct epsilon<glm::mat<C, R, T, Q>> {
    static glm::mat<C, R, T, Q> value() { return glm::mat<C, R, T, Q>{0} + epsilon<T>::value(); }
};

template <typename T>
struct min {
    static T value() { return std::numeric_limits<T>::min(); }
};

template <glm::length_t L, typename T, glm::qualifier Q>
struct min<glm::vec<L, T, Q>> {
    static glm::vec<L, T, Q> value() { return glm::vec<L, T, Q>{min<T>()}; }
};

template <glm::length_t C, glm::length_t R, typename T, glm::qualifier Q>
struct min<glm::mat<C, R, T, Q>> {
    static glm::mat<C, R, T, Q> value() { return glm::mat<C, R, T, Q>{0} + min<T>(); }
};

template <typename T>
struct almostEqual {
    template <typename U = T>
    static bool value(const T& x, const T& y, int ulp)
        requires(std::is_floating_point_v<U>)
    {
        return glm::equal(x, y, ulp);
    }

    template <typename U = T>
    static bool value(const T& x, const T& y, int)
        requires(!std::is_floating_point_v<U>)
    {
        return x == y;
    }
};

template <glm::length_t L, typename T, glm::qualifier Q>
struct almostEqual<glm::vec<L, T, Q>> {
    template <typename U = T>
    static bool value(const glm::vec<L, T, Q>& x, const glm::vec<L, T, Q>& y, int ulp)
        requires(std::is_floating_point_v<U>)
    {
        return glm::all(glm::equal(x, y, ulp));
    }

    template <typename U = T>
    static bool value(const glm::vec<L, T, Q>& x, const glm::vec<L, T, Q>& y, int)
        requires(!std::is_floating_point_v<U>)
    {
        return x == y;
    }
};

template <glm::length_t C, glm::length_t R, typename T, glm::qualifier Q>
struct almostEqual<glm::mat<C, R, T, Q>> {
    template <typename U = T>
    static bool value(const glm::mat<C, R, T, Q>& x, const glm::mat<C, R, T, Q>& y, int ulp)
        requires(std::is_floating_point_v<U>)
    {
        return glm::all(glm::equal(x, y, ulp));
    }

    template <typename U = T>
    static bool value(const glm::mat<C, R, T, Q>& x, const glm::mat<C, R, T, Q>& y, int /*ulp*/)
        requires(!std::is_floating_point_v<U>)
    {
        return x == y;
    }
};

}  // namespace detail

/**
 * Utility function to create a matrix filled with a constant.
 * For example:
 * @code{.cpp}
 * auto m = util::filled<mat3>(3.16);
 * // | 3.16 3.16 3.16 |
 * // | 3.16 3.16 3.16 |
 * // | 3.16 3.16 3.16 |
 * @endcode
 */
template <typename M, typename T = M::value_type>
M filled(T v) {
    return M{T(0)} + v;
}

template <typename T>
T epsilon() {
    return detail::epsilon<T>::value();
}

template <typename T>
bool almostEqual(const T& x, const T& y, int ulp = 2) {
    return detail::almostEqual<T>::value(x, y, ulp);
}

template <typename T>
glm::vec<3, T> transformPos(const glm::mat<4, 4, T>& m, const glm::vec<3, T>& pos) {
    const glm::vec<4, T> result{m * glm::vec<4, T>{pos, T{1}}};
    return glm::vec<3, T>{result} / result.w;
}

template <typename T>
glm::vec<3, T> transformNormal(const glm::mat<4, 4, T>& modelViewMatrix,
                               const glm::vec<3, T>& normal) {
    return glm::transpose(glm::inverse(Matrix<3, T>{modelViewMatrix})) * normal;
}

/**
 * Return a vector that is orthogonal to @p vec and (1, 0, 0). If @p vec and (1, 0, 0) are
 * co-aligned the result is (0, 1, 0).
 */
template <typename T>
    requires ::std::is_floating_point_v<T>
glm::vec<3, T> orthvec(glm::vec<3, T> vec) {
    const glm::vec<3, T> u{1, 0, 0};
    const auto n = glm::normalize(vec);
    const auto p = glm::dot(u, n);
    if (std::abs(p) != T{1}) {
        return glm::normalize(u - p * n);
    } else {
        return {0, 1, 0};
    }
}

/**
 * Calculate the rotation matrix for rotating the vector @p v1 onto @p v2.
 */
template <typename T>
    requires std::is_floating_point_v<T>
glm::mat<4, 4, T> rotation(glm::vec<3, T> v1, glm::vec<3, T> v2) {
    const auto axis = glm::cross(v1, v2);
    if (auto l = glm::length(axis); l > 1.0e-6f) {
        return glm::rotate(std::acos(glm::dot(v1, v2)), axis / l);
    } else if (glm::dot(v1, v2) > 0) {
        return {1};
    } else {
        return glm::rotate(glm::pi<T>(), orthvec(v1));
    }
}

}  // namespace util

}  // namespace inviwo

namespace glm {
namespace detail {
#ifdef DARWIN
// Adding missing template specialization for size_t
// Needed in inviwo/dev/ext/glm/gtx/string_cast.inl
// when size_t is a unsigned long
template <>
struct prefix<size_t> {
    GLM_FUNC_QUALIFIER static const char* value() { return "u64"; }
};
#endif
}  // namespace detail

// Get function for the glm vecs. std::get is not a customization point
template <std::size_t N, glm::length_t L, typename T, glm::qualifier Q>
decltype(auto) get(const glm::vec<L, T, Q>& vec) {
    return vec[N];
}

template <std::size_t N, glm::length_t L, typename T, glm::qualifier Q>
decltype(auto) get(glm::vec<L, T, Q>& vec) {
    return vec[N];
}

template <std::size_t N, glm::length_t C, glm::length_t R, typename T, glm::qualifier Q>
decltype(auto) get(const glm::mat<C, R, T, Q>& mat) {
    return mat[N];
}

template <std::size_t N, glm::length_t C, glm::length_t R, typename T, glm::qualifier Q>
decltype(auto) get(glm::mat<C, R, T, Q>& mat) {
    return mat[N];
}

}  // namespace glm

// Needed to get structured bindings to work for glm vecs
template <glm::length_t L, typename T, glm::qualifier Q>
struct std::tuple_size<glm::vec<L, T, Q>> : std::integral_constant<std::size_t, L> {};

template <std::size_t N, glm::length_t L, typename T, glm::qualifier Q>
struct std::tuple_element<N, glm::vec<L, T, Q>> {
    using type = glm::vec<L, T, Q>::value_type;
};

template <glm::length_t C, glm::length_t R, typename T, glm::qualifier Q>
struct std::tuple_size<glm::mat<C, R, T, Q>> : std::integral_constant<std::size_t, C> {};

template <std::size_t N, glm::length_t C, glm::length_t R, typename T, glm::qualifier Q>
struct std::tuple_element<N, glm::mat<C, R, T, Q>> {
    using type = glm::mat<C, R, T, Q>::col_type;
};
