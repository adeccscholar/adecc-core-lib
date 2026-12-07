// SPDX-FileCopyrightText: 2026 adecc Systemhaus GmbH
// SPDX-License-Identifier: LicenseRef-PolyForm-Noncommercial-1.0.0
#pragma once

#include "../generator.h"
#include <tuple>
#include <string>
#include <optional>
#include <map>
#include <stdexcept>
#include <version>

namespace adecc::tests {
   namespace generator_test {
      struct Counts {
         int iCopies{};
         int iMoves{};
         };

      template<bool Copy, bool Move>
      struct Value {
         Counts* pCounts;
         int iValue;
         Value(Counts& aCounts, int i) noexcept : pCounts{&aCounts}, iValue{i} {}
         Value(Value const& aValue) requires Copy
            : pCounts{aValue.pCounts}, iValue{aValue.iValue} { ++pCounts->iCopies; }
         Value(Value const&) requires (!Copy) = delete;
         Value(Value&& aValue) noexcept requires Move
            : pCounts{aValue.pCounts}, iValue{std::exchange(aValue.iValue, -1)} { ++pCounts->iMoves; }
         Value(Value&&) requires (!Move) = delete;
         };

      template<template<class> class generator_ty, class value_ty>
      generator_ty<value_ty> Produce(Counts& aCounts) {
         value_ty aValue{aCounts, 42};
         co_yield generator_detail::Transfer(aValue);
         }

      inline void Check(bool boResult) {
         if(!boResult) throw std::runtime_error{"Generator transfer regression"};
         }

      template<template<class> class generator_ty, bool Copy, bool Move>
      void TestTransfer() {
         using value_ty = Value<Copy, Move>;
         static_assert(std::ranges::input_range<generator_ty<value_ty>>);
         Counts aCounts;
         auto aGenerator = Produce<generator_ty, value_ty>(aCounts);
         auto aMoved = std::move(aGenerator);
         auto aIter = aMoved.begin();
         Check(aIter != aMoved.end());
         Check(aMoved.begin()->iValue == 42);
         value_ty aResult{std::ranges::iter_move(aIter)};
         Check(aResult.iValue == 42);
         ++aIter;
         Check(aIter == aMoved.end());
         Check(aMoved.begin() == aMoved.end());
         Check(aCounts.iCopies == (Move ? 0 : 2));
         Check(aCounts.iMoves == (Move ? 2 : 0));
         }

      template<template<class> class generator_ty, class identity_ty>
      generator_ty<std::tuple<identity_ty, std::string, std::optional<std::string>, std::string>>
      ProduceRows() {
         using row_ty = std::tuple<identity_ty, std::string, std::optional<std::string>, std::string>;
         for(identity_ty i{1}; i <= 20; ++i) {
            row_ty aRow{i, std::to_string(i), std::nullopt, "Language"};
            co_yield std::move(aRow);
            }
         }

      template<template<class> class generator_ty, class identity_ty>
      void TestRows() {
         auto aGenerator = ProduceRows<generator_ty, identity_ty>();
         std::map<std::string, int> mpResult;
         for(auto aIter = aGenerator.begin(); aIter != aGenerator.end(); ++aIter) {
            auto aRow = std::ranges::iter_move(aIter);
            mpResult.emplace(std::move(std::get<1>(aRow)), static_cast<int>(std::get<0>(aRow)));
            }
         Check(mpResult.size() == 20 && mpResult.at("3") == 3 && mpResult.at("20") == 20);
#if defined(__cpp_lib_ranges_as_rvalue) && defined(__cpp_lib_ranges_to_container)
         auto mpPipeline = ProduceRows<generator_ty, identity_ty>()
            | std::views::as_rvalue
            | std::views::transform([](auto&& aRow) {
                 return std::make_pair(
                    std::get<1>(std::forward<decltype(aRow)>(aRow)),
                    std::get<0>(std::forward<decltype(aRow)>(aRow)));
                 })
            | std::ranges::to<std::map<std::string, int>>();
         Check(mpPipeline == mpResult);
#endif
         }

      template<template<class> class generator_ty>
      void TestGenerator() {
         TestTransfer<generator_ty, true, true>();
         TestTransfer<generator_ty, false, true>();
         TestTransfer<generator_ty, true, false>();
         TestRows<generator_ty, int>();
         TestRows<generator_ty, long long>();
         }
      }

   /**
   \brief Tests consuming access and copy fallback of both generator implementations.
   \details Checks construction counts, frame ownership, repeated begin and exhaustion.
   \throw std::runtime_error If a regression is detected.
   */
   inline void RunGeneratorTests() {
      generator_test::TestGenerator<SimpleGenerator>();
      generator_test::TestGenerator<StoppableGenerator>();
      }
   }
