// SPDX-FileCopyrightText: 2026 adecc Systemhaus GmbH
// SPDX-License-Identifier: LicenseRef-PolyForm-Noncommercial-1.0.0
#pragma once

#include "uuid.h"
#include "convert_core.h"

namespace adecc {
   template<> struct Convert<uuid, std::string> {
      static constexpr std::string apply(uuid const& aValue) {
         return aValue.toString();
         }
      };
   template<> struct Convert<std::string, uuid> {
      static constexpr uuid apply(std::string const& strValue) {
         return uuid{strValue};
         }
      };
   template<> struct Convert<std::string_view, uuid> {
      static constexpr uuid apply(std::string_view svValue) {
         return uuid{svValue};
         }
      };
   template<> struct Convert<char const*, uuid> {
      static constexpr uuid apply(char const* szValue) {
         return uuid{szValue};
         }
      };
   template<> struct Convert<uuid, std::wstring> {
      static constexpr std::wstring apply(uuid const& aValue) {
         auto const aChars = aValue.ToChars<wchar_t>();
         return std::wstring{aChars.data(), aChars.size()};
         }
      };
   }
