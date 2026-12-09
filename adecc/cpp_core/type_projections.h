#pragma once

// SPDX-FileCopyrightText: 2026 adecc Systemhaus GmbH
// SPDX-License-Identifier: LicenseRef-PolyForm-Noncommercial-1.0.0

/**
\file type_projections.h
\brief Statically checked structural projections of defined type lists.
\details Independent of type_transformations.h. Explicit destinations are
   resolved first; remaining source positions fill remaining destinations in order.
\version 1.0
\date 09.12.2026
\author Volker Hillmann (adecc Systemhaus GmbH)
*/

#include "type_lists.h"
#include "convert_core.h"

#include <array>
#include <concepts>
#include <cstddef>
#include <format>
#include <functional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>

namespace adecc {
   namespace projection_detail {
      enum class Kind { drop, source, mapping, value, initial, compute };
      inline constexpr std::size_t npos = static_cast<std::size_t>(-1);
      struct Empty {};

      /** \brief Describes a destination and its source dependencies.
      \details Lvalue payloads retain references; rvalue payloads are owned.
      \tparam K Operation kind.
      \tparam To Destination index.
      \tparam payload_ty Stored mapping, value or callable.
      \tparam From Source indices.
      */
      template<Kind K, std::size_t To, typename payload_ty, std::size_t... From>
      struct Binding {
         static constexpr Kind kind = K;
         static constexpr std::size_t target = To;
         static constexpr std::array<std::size_t, sizeof...(From)> sources{From...};
         using source_indices = std::index_sequence<From...>;
         payload_ty thePayload;
         };

      template<typename ty>
      struct IsBinding : std::false_type {};

      template<Kind K, std::size_t To, typename payload_ty, std::size_t... From>
      struct IsBinding<Binding<K, To, payload_ty, From...>> : std::true_type {};

      template<typename ty>
      concept binding = IsBinding<std::remove_cvref_t<ty>>::value;

      template<std::size_t N, std::size_t M>
      struct Plan {
         bool boValid{true};
         std::array<std::size_t, M> arrBindings{};
         std::array<std::size_t, M> arrSources{};
         std::array<std::size_t, N> arrUses{};
         };

      /** \brief Resolves structural operations without runtime state.
      \details Explicit source and mapping bindings remove their source from
         implicit transfer. Compute dependencies do not. Dropped sources remain
         available for explicit bindings. All remaining sources must be used.
      \tparam N Source arity.
      \tparam M Destination arity.
      \tparam bindings_ty Binding types.
      \returns The resolved plan and its validity.
      */
      template<std::size_t N, std::size_t M, binding... bindings_ty>
      consteval Plan<N, M> MakePlan() {
         Plan<N, M> aPlan;
         aPlan.arrBindings.fill(npos);
         aPlan.arrSources.fill(npos);
         std::array<bool, N> arrExcluded{};
         std::size_t uBinding{};

         auto fnRegister = [&]<typename binding_ty>() {
            using B = std::remove_cvref_t<binding_ty>;
            for(auto uSource : B::sources) {
               if(uSource >= N) {
                  aPlan.boValid = false;
                  return;
                  }
               }

            if constexpr(B::kind == Kind::drop) {
               for(auto uSource : B::sources) arrExcluded[uSource] = true;
               }
            else {
               if(B::target >= M || aPlan.arrBindings[B::target] != npos) {
                  aPlan.boValid = false;
                  return;
                  }
               aPlan.arrBindings[B::target] = uBinding;
               for(auto uSource : B::sources) ++aPlan.arrUses[uSource];
               if constexpr(B::kind == Kind::source || B::kind == Kind::mapping) {
                  arrExcluded[B::sources[0]] = true;
                  }
               }
            ++uBinding;
            };
         (fnRegister.template operator()<bindings_ty>(), ...);
         if(!aPlan.boValid) return aPlan;

         std::size_t uSource{};
         for(std::size_t uTarget{}; uTarget < M; ++uTarget) {
            if(aPlan.arrBindings[uTarget] != npos) continue;
            while(uSource < N && arrExcluded[uSource]) ++uSource;
            if(uSource == N) {
               aPlan.boValid = false;
               return aPlan;
               }
            aPlan.arrSources[uTarget] = uSource;
            ++aPlan.arrUses[uSource++];
            }
         while(uSource < N && arrExcluded[uSource]) ++uSource;
         aPlan.boValid = (uSource == N);
         return aPlan;
         }

      template<auto P, std::size_t I, typename source_ty>
      using source_arg_ty = std::conditional_t<(P.arrUses[I] > 1),
         std::add_lvalue_reference_t<std::add_const_t<std::remove_reference_t<
            decltype(std::get<I>(std::declval<source_ty>()))>>>,
         decltype(std::get<I>(std::declval<source_ty>()))>;

      template<auto P, std::size_t I, typename source_ty>
      constexpr source_arg_ty<P, I, source_ty&&> ReadSource(source_ty&& theSource) {
         return std::get<I>(std::forward<source_ty>(theSource));
         }

      template<typename from_ty, typename to_ty>
      concept transferable =
         (std::same_as<std::remove_cvref_t<from_ty>, to_ty> &&
          std::constructible_from<to_ty, from_ty>) ||
         HasConvertTo<from_ty, to_ty>;

      template<typename to_ty, typename from_ty>
         requires transferable<from_ty&&, to_ty>
      constexpr to_ty Transfer(from_ty&& theValue) {
         if constexpr(std::same_as<std::remove_cvref_t<from_ty>, to_ty> &&
                      std::constructible_from<to_ty, from_ty&&>) {
            return to_ty(std::forward<from_ty>(theValue));
            }
         else {
            return ConvertTo<to_ty>(std::forward<from_ty>(theValue));
            }
         }

      template<typename map_ty, typename key_ty, typename to_ty>
      concept associative_mapping = requires(map_ty& theMap, key_ty const& theKey) {
         typename std::remove_cvref_t<map_ty>::key_type;
         typename std::remove_cvref_t<map_ty>::mapped_type;
         requires std::same_as<typename std::remove_cvref_t<map_ty>::key_type, key_ty>;
         requires std::same_as<typename std::remove_cvref_t<map_ty>::mapped_type, to_ty>;
         { theMap.find(theKey) == theMap.end() } -> std::convertible_to<bool>;
         requires std::constructible_from<to_ty, decltype((theMap.find(theKey)->second))>;
         };

      template<typename fn_ty, typename to_ty, typename... args_ty>
      concept computable = std::invocable<fn_ty, args_ty...> &&
         transferable<std::invoke_result_t<fn_ty, args_ty...>, to_ty>;

      template<typename key_ty>
      std::string FormatKey(key_ty const& theKey) {
         if constexpr(std::same_as<key_ty, std::string> ||
                      std::same_as<key_ty, std::string_view>)
            return std::format("{:?}", theKey);
         else if constexpr(std::formattable<key_ty const&, char>)
            return std::format("{}", theKey);
         else if constexpr(std::is_enum_v<key_ty>)
            return std::format("{}", static_cast<std::underlying_type_t<key_ty>>(theKey));
         else return "<unformattable>";
         }

      template<auto P, std::size_t To, typename to_ty, typename source_ty,
               typename bindings_ty>
      consteval bool ValidPosition() {
         constexpr auto uBinding = P.arrBindings[To];
         if constexpr(uBinding == npos) {
            return transferable<source_arg_ty<P, P.arrSources[To], source_ty>, to_ty>;
            }
         else {
            using B = std::remove_cvref_t<std::tuple_element_t<uBinding, bindings_ty>>;
            using binding_ref_ty = std::add_lvalue_reference_t<std::remove_reference_t<
               std::tuple_element_t<uBinding, bindings_ty>>>;
            using payload_ty = decltype((std::declval<binding_ref_ty>().thePayload));
            if constexpr(B::kind == Kind::initial) {
               return std::default_initializable<to_ty>;
               }
            else if constexpr(B::kind == Kind::value) {
               return transferable<decltype(std::as_const(std::declval<binding_ref_ty>().thePayload)), to_ty>;
               }
            else if constexpr(B::kind == Kind::source) {
               return transferable<source_arg_ty<P, B::sources[0], source_ty>, to_ty>;
               }
            else if constexpr(B::kind == Kind::mapping) {
               using key_ty = std::remove_cvref_t<source_arg_ty<P, B::sources[0], source_ty>>;
               return associative_mapping<payload_ty, key_ty, to_ty> ||
                      computable<payload_ty, to_ty, key_ty const&>;
               }
            else {
               return []<std::size_t... From>(std::index_sequence<From...>) {
                  return computable<payload_ty, to_ty, source_arg_ty<P, From, source_ty>...>;
                  }(typename B::source_indices{});
               }
            }
         }

      template<typename from_list_ty, typename to_list_ty, typename source_ty,
               binding... bindings_ty>
      consteval bool ValidProjection() {
         constexpr auto P = MakePlan<
            std::tuple_size_v<typename from_list_ty::type_list>,
            std::tuple_size_v<typename to_list_ty::type_list>, bindings_ty...>();
         if constexpr(!P.boValid) return false;
         else return []<auto aPlan, std::size_t... To>(std::index_sequence<To...>) {
            return (ValidPosition<aPlan, To,
               std::tuple_element_t<To, typename to_list_ty::type_list>,
               source_ty, std::tuple<bindings_ty...>>() && ...);
            }.template operator()<P>(std::make_index_sequence<
               std::tuple_size_v<typename to_list_ty::type_list>>{});
         }

      template<auto P, typename to_ty, typename fn_ty, typename source_ty,
               std::size_t... From>
      constexpr to_ty Compute(fn_ty& theFunction, source_ty&& theSource,
                              std::index_sequence<From...>) {
         return Transfer<to_ty>(std::invoke(theFunction,
            ReadSource<P, From>(std::forward<source_ty>(theSource))...));
         }

      template<auto P, std::size_t To, typename to_ty, typename source_ty,
               typename bindings_ty>
      constexpr to_ty ProjectPosition(source_ty&& theSource, bindings_ty& theBindings) {
         constexpr auto uBinding = P.arrBindings[To];
         if constexpr(uBinding == npos) {
            return Transfer<to_ty>(ReadSource<P, P.arrSources[To]>(
               std::forward<source_ty>(theSource)));
            }
         else {
            auto& aBinding = std::get<uBinding>(theBindings);
            using B = std::remove_cvref_t<decltype(aBinding)>;
            if constexpr(B::kind == Kind::initial) {
               return to_ty{};
               }
            else if constexpr(B::kind == Kind::value) {
               return Transfer<to_ty>(std::as_const(aBinding.thePayload));
               }
            else if constexpr(B::kind == Kind::source) {
               return Transfer<to_ty>(ReadSource<P, B::sources[0]>(
                  std::forward<source_ty>(theSource)));
               }
            else if constexpr(B::kind == Kind::mapping) {
               auto const& theKey = std::get<B::sources[0]>(theSource);
               auto& theMapping = aBinding.thePayload;
               using key_ty = std::remove_cvref_t<decltype(theKey)>;
               if constexpr(associative_mapping<decltype(theMapping), key_ty, to_ty>) {
                  auto aIter = theMapping.find(theKey);
                  if(aIter == theMapping.end()) {
                     throw std::out_of_range(std::format(
                        "Projection: key not found at source index {}, target index {}, key={}",
                        B::sources[0], To, FormatKey(theKey)));
                     }
                  return to_ty(aIter->second);
                  }
               else {
                  return Transfer<to_ty>(std::invoke(theMapping, theKey));
                  }
               }
            else {
               return Compute<P, to_ty>(aBinding.thePayload,
                  std::forward<source_ty>(theSource), typename B::source_indices{});
               }
            }
         }

      template<auto P, typename result_ty, typename source_ty,
               typename bindings_ty, std::size_t... To>
      constexpr result_ty Project(source_ty&& theSource, bindings_ty& theBindings,
                                  std::index_sequence<To...>) {
         return result_ty{ProjectPosition<P, To, std::tuple_element_t<To, result_ty>>(
            std::forward<source_ty>(theSource), theBindings)...};
         }
      }

   namespace projection {
      /** \brief Excludes source positions from implicit transfer.
      \tparam From Original source indices.
      \returns Structural binding.
      */
      template<std::size_t... From>
      constexpr projection_detail::Binding<projection_detail::Kind::drop,
         projection_detail::npos, projection_detail::Empty, From...> DropSource() {
         return {};
         }

      /** \brief Transfers a source position to an explicit destination.
      \tparam From Source index.
      \tparam To Destination index.
      \returns Structural binding.
      */
      template<std::size_t From, std::size_t To>
      constexpr projection_detail::Binding<projection_detail::Kind::source,
         To, projection_detail::Empty, From> BindSource() {
         return {};
         }

      /** \brief Binds a lookup or unary mapping to a destination.
      \tparam From Source index.
      \tparam To Destination index.
      \tparam mapping_ty Mapping storage type.
      \param theMapping Map or callable.
      \returns Mapping binding.
      */
      template<std::size_t From, std::size_t To, typename mapping_ty>
      constexpr projection_detail::Binding<projection_detail::Kind::mapping,
         To, mapping_ty, From> BindMapping(mapping_ty&& theMapping) {
         return {std::forward<mapping_ty>(theMapping)};
         }

      /** \brief Supplies a reusable value for a destination.
      \tparam To Destination index.
      \tparam value_ty Value storage type.
      \param theValue Value to read without consuming.
      \returns Value binding.
      */
      template<std::size_t To, typename value_ty>
      constexpr projection_detail::Binding<projection_detail::Kind::value,
         To, value_ty> BindValue(value_ty&& theValue) {
         return {std::forward<value_ty>(theValue)};
         }

      /** \brief Value-initializes a destination.
      \tparam To Destination index.
      \returns Initialization binding.
      */
      template<std::size_t To>
      constexpr projection_detail::Binding<projection_detail::Kind::initial,
         To, projection_detail::Empty> BindDefault() {
         return {};
         }

      /** \brief Computes a destination from zero or more source positions.
      \tparam To Destination index.
      \tparam From Source indices, including repeated positions.
      \tparam callable_ty Callable storage type.
      \param theFunction Callable or member pointer.
      \returns Computation binding.
      */
      template<std::size_t To, std::size_t... From, typename callable_ty>
      constexpr projection_detail::Binding<projection_detail::Kind::compute,
         To, callable_ty, From...> BindCompute(callable_ty&& theFunction) {
         return {std::forward<callable_ty>(theFunction)};
         }
      }

   /** \brief Projects a source tuple into a different destination structure.
   \details Resolves the structural plan at compile time. Repeated source
      positions are read as const references; uniquely used positions retain
      the source value category. BindValue is always non-consuming.
   \tparam from_list_ty Source type list.
   \tparam to_list_ty Destination type list.
   \tparam source_ty Source tuple reference type.
   \tparam bindings_ty Structural binding types.
   \param theSource Source tuple.
   \param theBindings Explicit structural operations.
   \returns Destination tuple.
   \throw std::out_of_range If an associative mapping lacks its key.
   \throw ... Exceptions from mappings, conversions or computations.
   \pre The source matches the source type list.
   \post Each destination is constructed exactly once.
   \note Callables must not invalidate references to source elements.
   */
   template<defined_type_list_ty from_list_ty, defined_type_list_ty to_list_ty,
            typename source_ty, projection_detail::binding... bindings_ty>
      requires (defined_type_list_row<from_list_ty, std::remove_cvref_t<source_ty>> &&
         projection_detail::ValidProjection<from_list_ty, to_list_ty,
            source_ty&&, bindings_ty...>())
   constexpr typename to_list_ty::type_list Projection(source_ty&& theSource,
                                                        bindings_ty&&... theBindings) {
      using result_ty = typename to_list_ty::type_list;
      constexpr auto P = projection_detail::MakePlan<
         std::tuple_size_v<typename from_list_ty::type_list>,
         std::tuple_size_v<result_ty>, bindings_ty...>();
      auto aBindings = std::forward_as_tuple(theBindings...);
      return projection_detail::Project<P, result_ty>(
         std::forward<source_ty>(theSource), aBindings,
         std::make_index_sequence<std::tuple_size_v<result_ty>>{});
      }
   }
