// std::inplace_vector (C++26, P0843) access header.
//
// If the standard library provides std::inplace_vector (libstdc++ 16 does), it is used
// directly. libc++ (the only C++ standard library on Android) has not implemented P0843
// yet, even in LLVM 23. In that case this header provides a small polyfill with the same
// name and interface, so the application code is written against std::inplace_vector
// either way and drops the polyfill automatically once libc++ ships the real thing.
//
// SDL3DEMO_INPLACE_VECTOR_POLYFILL is 1 when the polyfill is active.
#pragma once

#include <version>

#if __has_include(<inplace_vector>)
#include <inplace_vector>
#endif

#if defined(__cpp_lib_inplace_vector)

#define SDL3DEMO_INPLACE_VECTOR_POLYFILL 0

#else

#define SDL3DEMO_INPLACE_VECTOR_POLYFILL 1

#include <algorithm>
#include <cstddef>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <new>
#include <stdexcept>
#include <type_traits>
#include <utility>

// Adding declarations to namespace std is formally undefined behaviour. It is done here
// so the application code can use the standard name. Remove this block once libc++
// implements P0843.
namespace std
{
template <class T, size_t N>
class inplace_vector
{
public:
    using value_type             = T;
    using size_type              = size_t;
    using difference_type        = ptrdiff_t;
    using reference              = T&;
    using const_reference        = const T&;
    using pointer                = T*;
    using const_pointer          = const T*;
    using iterator               = T*;
    using const_iterator         = const T*;
    using reverse_iterator       = std::reverse_iterator<iterator>;
    using const_reverse_iterator = std::reverse_iterator<const_iterator>;

    inplace_vector() noexcept = default;

    inplace_vector(initializer_list<T> init)
    {
        for (const T& value : init) {
            push_back(value);
        }
    }

    inplace_vector(const inplace_vector& other)
    {
        for (const T& value : other) {
            unchecked_push_back(value);
        }
    }

    inplace_vector(inplace_vector&& other) noexcept(is_nothrow_move_constructible_v<T>)
    {
        for (T& value : other) {
            unchecked_push_back(std::move(value));
        }
    }

    inplace_vector& operator=(const inplace_vector& other)
    {
        if (this != &other) {
            clear();
            for (const T& value : other) {
                unchecked_push_back(value);
            }
        }
        return *this;
    }

    inplace_vector& operator=(inplace_vector&& other) noexcept(is_nothrow_move_constructible_v<T>)
    {
        if (this != &other) {
            clear();
            for (T& value : other) {
                unchecked_push_back(std::move(value));
            }
        }
        return *this;
    }

    ~inplace_vector() { clear(); }

    // capacity
    static constexpr size_type capacity() noexcept { return N; }
    static constexpr size_type max_size() noexcept { return N; }
    size_type size() const noexcept { return m_size; }
    bool empty() const noexcept { return m_size == 0; }

    // element access
    T* data() noexcept { return std::launder(reinterpret_cast<T*>(m_storage)); }
    const T* data() const noexcept { return std::launder(reinterpret_cast<const T*>(m_storage)); }

    reference operator[](size_type i) { return data()[i]; }
    const_reference operator[](size_type i) const { return data()[i]; }

    reference at(size_type i)
    {
        if (i >= m_size) {
            throw out_of_range("inplace_vector::at");
        }
        return data()[i];
    }

    const_reference at(size_type i) const
    {
        if (i >= m_size) {
            throw out_of_range("inplace_vector::at");
        }
        return data()[i];
    }

    reference front() { return data()[0]; }
    const_reference front() const { return data()[0]; }
    reference back() { return data()[m_size - 1]; }
    const_reference back() const { return data()[m_size - 1]; }

    // iterators
    iterator begin() noexcept { return data(); }
    const_iterator begin() const noexcept { return data(); }
    iterator end() noexcept { return data() + m_size; }
    const_iterator end() const noexcept { return data() + m_size; }
    const_iterator cbegin() const noexcept { return begin(); }
    const_iterator cend() const noexcept { return end(); }
    reverse_iterator rbegin() noexcept { return reverse_iterator(end()); }
    const_reverse_iterator rbegin() const noexcept { return const_reverse_iterator(end()); }
    reverse_iterator rend() noexcept { return reverse_iterator(begin()); }
    const_reverse_iterator rend() const noexcept { return const_reverse_iterator(begin()); }

    // modifiers
    template <class... Args>
    reference unchecked_emplace_back(Args&&... args)
    {
        T* slot = reinterpret_cast<T*>(m_storage) + m_size;
        std::construct_at(slot, std::forward<Args>(args)...);
        ++m_size;
        return back();
    }

    template <class... Args>
    pointer try_emplace_back(Args&&... args)
    {
        if (m_size == N) {
            return nullptr;
        }
        return std::addressof(unchecked_emplace_back(std::forward<Args>(args)...));
    }

    template <class... Args>
    reference emplace_back(Args&&... args)
    {
        if (m_size == N) {
            throw bad_alloc();
        }
        return unchecked_emplace_back(std::forward<Args>(args)...);
    }

    reference push_back(const T& value) { return emplace_back(value); }
    reference push_back(T&& value) { return emplace_back(std::move(value)); }
    pointer try_push_back(const T& value) { return try_emplace_back(value); }
    pointer try_push_back(T&& value) { return try_emplace_back(std::move(value)); }
    reference unchecked_push_back(const T& value) { return unchecked_emplace_back(value); }
    reference unchecked_push_back(T&& value) { return unchecked_emplace_back(std::move(value)); }

    void pop_back()
    {
        --m_size;
        std::destroy_at(data() + m_size);
    }

    void clear() noexcept
    {
        std::destroy(begin(), end());
        m_size = 0;
    }

    iterator erase(const_iterator first, const_iterator last)
    {
        T* const f = begin() + (first - cbegin());
        T* const l = begin() + (last - cbegin());
        if (f != l) {
            T* const new_end = std::move(l, end(), f);
            std::destroy(new_end, end());
            m_size -= static_cast<size_type>(l - f);
        }
        return f;
    }

    iterator erase(const_iterator pos) { return erase(pos, pos + 1); }

    friend bool operator==(const inplace_vector& a, const inplace_vector& b)
    {
        return std::equal(a.begin(), a.end(), b.begin(), b.end());
    }

private:
    alignas(T) unsigned char m_storage[sizeof(T) * (N == 0 ? 1 : N)];
    size_type m_size = 0;
};

template <class T, size_t N, class Pred>
typename inplace_vector<T, N>::size_type erase_if(inplace_vector<T, N>& c, Pred pred)
{
    const auto it      = std::remove_if(c.begin(), c.end(), pred);
    const auto removed = static_cast<typename inplace_vector<T, N>::size_type>(c.end() - it);
    c.erase(it, c.end());
    return removed;
}
} // namespace std

#endif
