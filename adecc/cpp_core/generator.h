// SPDX-FileCopyrightText: 2021 - 2026 adecc Systemhaus GmbH
// SPDX-License-Identifier: LicenseRef-PolyForm-Noncommercial-1.0.0

/**
\file generator.h
\brief Coroutine-based pull generator used as a lazy typed source.

\details
Implements a move-only generator with iterator integration, value buffering, exception propagation, and
explicit coroutine lifetime management. It supports lazy data movement without forcing materialization and
is used by file and database-related flows.

\par Architectural background
This header follows the architecture described by Volker Hillmann in
*Rethinking C++ (C++ neu denken)*, especially:
- "Source and Sink: Data Flows in Type Space".
- "Ranges as a Universal Data Model".
- "Ranges, Lazy Processing, and Materialization".
- "Data Movement Between Source and Sink".

\see ARCHITECTURE.md#source-transformation-and-sink

\version 1.1
\date 07.12.2026
\author Volker Hillmann (adecc Systemhaus GmbH)

\copyright Copyright © 2021 - 2026 adecc Systemhaus GmbH

\licenseblock{LicenseRef-PolyForm-Noncommercial-1.0.0}
This file is licensed under the PolyForm Noncommercial License 1.0.0.
Use, modification, and distribution are permitted only as defined by that license.
The complete and controlling terms are available at
https://polyformproject.org/licenses/noncommercial/1.0.0/.
Any use not permitted by that license requires separate permission or a separate
license from adecc Systemhaus GmbH.
\endlicenseblock

*/

#pragma once

#include <coroutine>
#include <concepts>
#include <exception>
#include <ranges>
#include <type_traits>
#include <utility>
#include <stop_token>
#include <cstdint>
#include <optional>
#include <memory>
#include <stdexcept>
#include <iterator>

namespace adecc {

   namespace generator_detail {
      /**
      \brief Selects consuming access, with copy fallback.
      \details Ordinary iterator access remains non-consuming. Use iter_move or as_rvalue to transfer ownership.
      \tparam ty Buffered value type.
      \param aValue Buffered value.
      \returns Rvalue reference if constructible from an rvalue, otherwise const lvalue reference.
      */
      template<class ty>
      constexpr decltype(auto) Transfer(ty& aValue) noexcept {
         if constexpr(std::is_move_constructible_v<ty>) return std::move(aValue);
         else return std::as_const(aValue);
         }
      }

   template <typename ty>
   class SimpleGenerator {
   public:
      struct promise_type {
         using handle_type = std::coroutine_handle<promise_type>;

         std::optional<ty>        current_;
         std::exception_ptr      error_;
         bool started_{ false };

         // Required: creates the generator object for the caller
         SimpleGenerator get_return_object() noexcept {
            return SimpleGenerator{ handle_type::from_promise(*this) };
         }
         // Start/end: the caller explicitly resumes the coroutine
         std::suspend_always initial_suspend() const noexcept { return {}; }
         std::suspend_always final_suspend()   const noexcept { return {}; }

         // No explicit return value for a pull generator
         void return_void() noexcept {}

         // Value transfer: buffer ty by value
         template<class U>
            requires (std::is_constructible_v<ty, U&&> ||
                      std::is_constructible_v<ty, std::remove_reference_t<U> const&>)
         std::suspend_always yield_value(U&& aValue)
            noexcept(std::is_constructible_v<ty, U&&>
               ? std::is_nothrow_constructible_v<ty, U&&>
               : std::is_nothrow_constructible_v<ty, std::remove_reference_t<U> const&>) {
            if constexpr(std::is_constructible_v<ty, U&&>)
               current_.emplace(std::forward<U>(aValue));
            else
               current_.emplace(std::as_const(aValue));
            return {};
            }

         // Store exceptions in the promise and rethrow them later
         void unhandled_exception() noexcept { error_ = std::current_exception(); }

         // C++20: no await_transform is required
      };

      using handle_type = std::coroutine_handle<promise_type>;

      // ——— CTORs/DTORs/Assign ————————————————————————————————————————————————
      explicit SimpleGenerator(handle_type h = nullptr) noexcept : h_(h) {}

      SimpleGenerator(SimpleGenerator&& other) noexcept : h_(std::exchange(other.h_, {})) {}
      SimpleGenerator& operator=(SimpleGenerator&& other) noexcept {
         if (this != &other) {
            destroy_();
            h_ = std::exchange(other.h_, {});
         }
         return *this;
      }

      SimpleGenerator(SimpleGenerator const&) = delete;
      SimpleGenerator& operator=(SimpleGenerator const&) = delete;

      ~SimpleGenerator() { destroy_(); }

      // ——— Iterator (input-iterator) ————————————————————————————————————————
      class iterator {
      public:
         using iterator_concept = std::input_iterator_tag;
         using difference_type = std::ptrdiff_t;
         using value_type = ty;

         iterator() noexcept = default;
         explicit iterator(handle_type h) : h_(h) {
            advance_();  // beim Begin direkt zur ersten yield-Position
         }

         // Sentinel-Style
         friend bool operator==(iterator const& it, std::default_sentinel_t) noexcept { return !it.h_; }

         // Dereference returns a reference to the buffered value
         value_type& operator*() const {
            check_ok_();
            return *h_.promise().current_;
         }

         value_type* operator->() const {
            return std::addressof(operator*());
         }

         /** \brief Provides consuming access through the ranges customization point. */
         friend decltype(auto) iter_move(iterator const& aIter) {
            return generator_detail::Transfer(*aIter);
            }

         // ++ advances to the next yield position
         iterator& operator++() {
            check_ok_();
            h_.promise().current_.reset();
            if (!h_.done()) {
               h_.resume();
            }
            if (h_.done()) {
               // At the end, propagate any exception and clear the handle
               rethrow_if_failed_();
               h_ = nullptr;
            }
            return *this;
         }
         void operator++(int) { (void)++(*this); }

      private:
         void advance_() {
            if (!h_) return;
            if (!h_.promise().started_) {
               h_.promise().started_ = true;
               if (!h_.done()) h_.resume();
            }
            if (h_.done()) {
               rethrow_if_failed_();
               h_ = nullptr;
            }
         }

         void check_ok_() const {
            if (!h_ || h_.done()) throw std::logic_error("Generator: invalid iterator");
            rethrow_if_failed_();
            if (!h_.promise().current_) throw std::logic_error("Generator: no current value");
            }

         void rethrow_if_failed_() const {
            if (!h_) return;
            if (h_.promise().error_) std::rethrow_exception(h_.promise().error_);
         }

      private:
         handle_type h_{};
      };

      // ——— Range-Facade ————————————————————————————————————————————————
      iterator begin() {
         return iterator{ h_ };
      }
      std::default_sentinel_t end() const noexcept {
         return {};
      }

      // Manuelles Ziehen (optional)
      bool next(ty& out)
         requires (std::is_move_assignable_v<ty> || std::is_copy_assignable_v<ty>) {
         if (!h_) return false;
         auto& p = h_.promise();
         p.started_ = true;
         p.current_.reset();
         if (!h_.done()) h_.resume();
         if (p.error_) std::rethrow_exception(p.error_);
         if (h_.done()) {
            destroy_();
            return false;
            }
         if constexpr(std::is_move_assignable_v<ty>)
            out = std::move(*p.current_);
         else
            out = std::as_const(*p.current_);
         return true;
         }

   private:
      void destroy_() noexcept {
         if (h_) {
            h_.destroy();
            h_ = nullptr;
         }
      }

   private:
      handle_type h_{};
   };


   template <class ty>
   class StoppableGenerator {
   public:
      struct promise_type {
         using handle_type = std::coroutine_handle<promise_type>;

         std::optional<ty>   current_;
         std::exception_ptr error_;
         bool               started_{ false };

         StoppableGenerator get_return_object() noexcept {
            return StoppableGenerator{ handle_type::from_promise(*this) };
         }
         std::suspend_always initial_suspend() const noexcept { return {}; }
         std::suspend_always final_suspend()   const noexcept { return {}; }
         void return_void() noexcept {}
         void unhandled_exception() noexcept { error_ = std::current_exception(); }

         template<class U>
            requires (std::is_constructible_v<ty, U&&> ||
                      std::is_constructible_v<ty, std::remove_reference_t<U> const&>)
         std::suspend_always yield_value(U&& aValue)
            noexcept(std::is_constructible_v<ty, U&&>
               ? std::is_nothrow_constructible_v<ty, U&&>
               : std::is_nothrow_constructible_v<ty, std::remove_reference_t<U> const&>) {
            if constexpr(std::is_constructible_v<ty, U&&>)
               current_.emplace(std::forward<U>(aValue));
            else
               current_.emplace(std::as_const(aValue));
            return {};
            }

         void rethrow_if_error() {
            if (error_) {
               auto e = std::exchange(error_, {});
               std::rethrow_exception(e);
            }
         }
      };

      using handle_type = std::coroutine_handle<promise_type>;

      class iterator {
      public:
         using iterator_concept = std::input_iterator_tag;
         using difference_type = std::ptrdiff_t;
         using value_type = ty;

         iterator() noexcept = default;
         explicit iterator(handle_type h) : h_(h) { advance_(); }

         value_type const& operator*() const {
            check_ok_();
            auto const& opt = h_.promise().current_;
            if (!opt) throw std::logic_error("Generator: deref without current value");
            return *opt;
         }
         value_type const* operator->() const {
            return std::addressof(operator*());
         }

         /** \brief Provides consuming access without changing ordinary const dereference. */
         friend decltype(auto) iter_move(iterator const& aIter) {
            aIter.check_ok_();
            return generator_detail::Transfer(aIter.h_.promise().current_.value());
            }

         iterator& operator++() {
            check_ok_();
            h_.promise().current_.reset();
            if (!h_.done())
               h_.resume();
            if (h_.done()) {
               h_.promise().rethrow_if_error();
               h_ = nullptr;
            }
            return *this;
         }
         void operator++(int) { (void)++(*this); }

         friend bool operator==(iterator const& it, std::default_sentinel_t) noexcept {
            return !it.h_;
         }

      private:
         void advance_() {
            if (!h_) return;
            if (!h_.promise().started_) {
               h_.promise().started_ = true;
               if (!h_.done())
                  h_.resume();
            }
            if (h_.done()) {
               h_.promise().rethrow_if_error();
               h_ = nullptr;
            }
         }
         void check_ok_() const {
            if (!h_ || h_.done()) throw std::logic_error("Generator: invalid iterator");
            // Propagate an exception only when the value is accessed
            if (h_.promise().error_) const_cast<promise_type&>(h_.promise()).rethrow_if_error();
         }

         handle_type h_{};
      };

   public:
      StoppableGenerator() noexcept = default;
      explicit StoppableGenerator(handle_type h) noexcept : h_(h) {}

      StoppableGenerator(StoppableGenerator&& other) noexcept
         : h_(std::exchange(other.h_, {})) {
      }
      StoppableGenerator& operator=(StoppableGenerator&& other) noexcept {
         if (this != &other) {
            destroy_();
            h_ = std::exchange(other.h_, {});
         }
         return *this;
      }

      StoppableGenerator(StoppableGenerator const&) = delete;
      StoppableGenerator& operator=(StoppableGenerator const&) = delete;

      ~StoppableGenerator() { destroy_(); }

      iterator begin() { return iterator{ h_ }; }
      std::default_sentinel_t end() const noexcept { return {}; }

      bool hasFrame() const noexcept { return static_cast<bool>(h_); }

   private:
      void destroy_() noexcept {
         if (h_) {
            // Do not resume again; just release the coroutine
            h_.destroy();
            h_ = nullptr;
         }
      }

      handle_type h_{};
   };



   /**
   \brief Convenience alias
   */
   template <class ty>
   using Generator = SimpleGenerator<ty>;


} // namespace adecc

