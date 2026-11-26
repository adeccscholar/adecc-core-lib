// SPDX-FileCopyrightText: 2026 adecc Systemhaus GmbH
// SPDX-License-Identifier: LicenseRef-PolyForm-Noncommercial-1.0.0
#pragma once
#include "value_types.h"
#include <cstddef>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>

namespace adecc::db::detail {
   /** \brief Tests the declared output tuple position for UUID semantics.
   \tparam tuple_ty Output tuple.
   \param uPosition Identity position.
   \returns True for uuid or optional uuid.
   */
   template<class tuple_ty, std::size_t... Is>
   constexpr bool IsUuidIdentity(std::size_t uPosition, std::index_sequence<Is...>) noexcept {
      return ((uPosition == Is &&
         (std::same_as<std::remove_cvref_t<std::tuple_element_t<Is, tuple_ty>>, adecc::uuid> ||
          std::same_as<std::remove_cvref_t<std::tuple_element_t<Is, tuple_ty>>, std::optional<adecc::uuid>>)) || ...);
      }

   constexpr bool IsIdentifierStart(char ch) noexcept {
      return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || ch == '_';
      }
   constexpr bool IsIdentifierChar(char ch) noexcept {
      return IsIdentifierStart(ch) || (ch >= '0' && ch <= '9');
      }
   inline void CheckUuidColumn(std::string_view svName) {
      if(svName.empty() || !IsIdentifierStart(svName.front()))
         throw std::invalid_argument{"UUID output requires a simple column identifier"};
      for(char ch : svName)
         if(!IsIdentifierChar(ch))
            throw std::invalid_argument{"UUID output requires a simple column identifier"};
      }
   constexpr bool EqualKeyword(std::string_view a, std::string_view b) noexcept {
      if(a.size() != b.size()) return false;
      for(std::size_t i{}; i < a.size(); ++i) {
         char ch = a[i];
         if(ch >= 'a' && ch <= 'z') ch = static_cast<char>(ch - 'a' + 'A');
         if(ch != b[i]) return false;
         }
      return true;
      }

   /** \brief Adds SQL Server OUTPUT to a single INSERT VALUES statement.
   \details Scans SQL tokens outside quoted strings, identifiers, comments
            and parentheses. Rejects unsupported forms instead of guessing.
   \param svSql Original INSERT.
   \param svName UUID column name.
   \returns INSERT with one aliased result column.
   \throw std::invalid_argument Unsupported SQL shape or column name.
   */
   inline std::string SqlServerUuidOutput(std::string_view svSql, std::string_view svName) {
      CheckUuidColumn(svName);
      std::size_t uDepth{}, uInsert = std::string_view::npos;
      bool boInsert{}, boFirst = true;
      for(std::size_t i{}; i < svSql.size();) {
         char const ch = svSql[i];
         if(ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') { ++i; continue; }
         if(svSql.substr(i, 2) == "--") {
            auto const uEnd = svSql.find('\n', i + 2);
            i = uEnd == std::string_view::npos ? svSql.size() : uEnd + 1;
            continue;
            }
         if(svSql.substr(i, 2) == "/*") {
            std::size_t uComments = 1;
            i += 2;
            while(i < svSql.size() && uComments) {
               if(svSql.substr(i, 2) == "/*") { ++uComments; i += 2; }
               else if(svSql.substr(i, 2) == "*/") { --uComments; i += 2; }
               else ++i;
               }
            if(uComments) throw std::invalid_argument{"Unterminated SQL comment"};
            continue;
            }
         if(ch == '\'' || ch == '"' || ch == '[') {
            char const chEnd = ch == '[' ? ']' : ch;
            ++i;
            bool boClosed{};
            while(i < svSql.size()) {
               if(svSql[i++] != chEnd) continue;
               if(i < svSql.size() && svSql[i] == chEnd) { ++i; continue; }
               boClosed = true;
               break;
               }
            if(!boClosed) throw std::invalid_argument{"Unterminated SQL quote"};
            continue;
            }
         if(ch == '(') { ++uDepth; ++i; continue; }
         if(ch == ')') {
            if(!uDepth) throw std::invalid_argument{"Unbalanced SQL parentheses"};
            --uDepth; ++i; continue;
            }
         if(ch == ';' && !uDepth) {
            if(uInsert == std::string_view::npos)
               throw std::invalid_argument{"Expected INSERT VALUES"};
            for(++i; i < svSql.size(); ++i)
               if(svSql[i] != ' ' && svSql[i] != '\t' && svSql[i] != '\r' && svSql[i] != '\n')
                  throw std::invalid_argument{"Multiple SQL statements are unsupported"};
            break;
            }
         if(IsIdentifierStart(ch)) {
            std::size_t const uStart = i++;
            while(i < svSql.size() && IsIdentifierChar(svSql[i])) ++i;
            if(uDepth) continue;
            auto const svToken = svSql.substr(uStart, i - uStart);
            if(boFirst) {
               boFirst = false;
               boInsert = EqualKeyword(svToken, "INSERT");
               if(!boInsert) throw std::invalid_argument{"UUID output requires INSERT"};
               }
            if(EqualKeyword(svToken, "OUTPUT"))
               throw std::invalid_argument{"UUID output is supplied by the adapter"};
            if(uInsert == std::string_view::npos &&
               (EqualKeyword(svToken, "VALUES") || EqualKeyword(svToken, "DEFAULT")))
               uInsert = uStart;
            continue;
            }
         ++i;
         }
      if(!boInsert || uDepth || uInsert == std::string_view::npos)
         throw std::invalid_argument{"UUID output requires INSERT VALUES or DEFAULT VALUES"};
      std::string strResult{svSql};
      strResult.insert(uInsert, " OUTPUT INSERTED.[" + std::string{svName} + "] AS __adecc_identity ");
      return strResult;
      }

   /** \brief Adds a MariaDB INSERT RETURNING clause.
   \param svSql Original INSERT.
   \param svName UUID column name.
   \returns SQL returning the UUID.
   \throw std::invalid_argument Invalid column name.
   */
   inline std::string MariaUuidOutput(std::string_view svSql, std::string_view svName) {
      CheckUuidColumn(svName);
      auto const uEnd = svSql.find_last_not_of(" \t\r\n");
      if(uEnd == std::string_view::npos) throw std::invalid_argument{"Empty INSERT"};
      std::size_t const uPosition = svSql[uEnd] == ';' ? uEnd : uEnd + 1;
      std::string strResult{svSql};
      strResult.insert(uPosition, " RETURNING " + std::string{svName} + " AS __adecc_identity");
      return strResult;
      }
   }
