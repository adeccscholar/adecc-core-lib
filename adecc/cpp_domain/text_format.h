// SPDX-FileCopyrightText: 2026 adecc Systemhaus GmbH
// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
#pragma once
#include <array>
#include <charconv>
#include <concepts>
#include <stdexcept>
#include <string>
#include <string_view>

namespace adecc::domain {
   /**
   \brief Append fixed decimal notation with configurable grouping.
   \details Uses a stack buffer and no temporary owning strings.
   \tparam T Floating-point type.
   \param strTarget Destination buffer.
   \param flValue Numeric value.
   \param iPrecision Fractional digit count.
   \param chDecimal Decimal separator.
   \param chGroup Thousands separator.
   \throw std::runtime_error Conversion failed or value is not finite.
   */
   template<std::floating_point T>
   void AppendGroupedFixed(std::string& strTarget,T flValue,int iPrecision,
                           char chDecimal=',',char chGroup='.') {
      std::array<char,128> arrDigits;
      if(iPrecision<0) throw std::invalid_argument("Negative precision");
      auto const aResult=std::to_chars(arrDigits.data(),arrDigits.data()+arrDigits.size(),
                                      flValue,std::chars_format::fixed,iPrecision);
      if(aResult.ec!=std::errc{}) throw std::runtime_error("Fixed decimal conversion failed");
      std::string_view svDigits(arrDigits.data(),static_cast<std::size_t>(aResult.ptr-arrDigits.data()));
      if(svDigits.starts_with('-')) {
         strTarget.push_back('-');
         svDigits.remove_prefix(1);
         }
      auto const uPoint=svDigits.find('.');
      auto const svInteger=svDigits.substr(0,uPoint);
      if(svInteger.empty() || svInteger.find_first_not_of("0123456789")!=std::string_view::npos)
         throw std::runtime_error("Non-finite fixed decimal value");
      std::size_t uFirst=svInteger.size()%3;
      if(!uFirst) uFirst=3;
      strTarget.append(svInteger.substr(0,uFirst));
      for(std::size_t uI=uFirst;uI<svInteger.size();uI+=3) {
         strTarget.push_back(chGroup);
         strTarget.append(svInteger.substr(uI,3));
         }
      if(uPoint!=std::string_view::npos) {
         strTarget.push_back(chDecimal);
         strTarget.append(svDigits.substr(uPoint+1));
         }
      }
   }
