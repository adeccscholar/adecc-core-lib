#pragma once
#include "../uuid.h"
#include "../value_types.h"
#include <type_traits>
#include <utility>

namespace adecc::tests {
   namespace uuid_test {
      constexpr uuid aFirst{"550e8400-e29b-41d4-a716-446655440000"};
      constexpr uuid aSame{"550E8400-E29B-41D4-A716-446655440000"};
      constexpr uuid aNext{"550e8400-e29b-41d4-a716-446655440001"};
      static_assert(aFirst == aSame && aFirst < aNext && aNext > aFirst);
      static_assert(aFirst <= aSame && aFirst >= aSame && aFirst != aNext);
      static_assert(aFirst.Version() == 4 && aFirst.HasRfcVariant());
      static_assert(uuid{}.IsNil());
      static_assert(sizeof(uuid) == 16 && std::is_trivially_copyable_v<uuid>);
      static_assert(std::is_nothrow_move_constructible_v<uuid>);
      static_assert(std::is_nothrow_move_assignable_v<uuid>);
      static_assert([] {
         uuid aValue;
         aValue = std::string_view{"550E8400-E29B-41D4-A716-446655440000"};
         uuid aCopy{aValue};
         uuid aMove{std::move(aCopy)};
         aCopy = std::move(aMove);
         return aCopy == aFirst && aCopy.ToChars() == aFirst.ToChars();
         }());
      static_assert(db_result_type<uuid> && db_result_type<std::optional<uuid>>);
      static_assert(db_param_atom<uuid>);
      static_assert(std::is_constructible_v<db_param, std::optional<uuid>>);
      }
   }
