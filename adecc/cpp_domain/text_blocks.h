// SPDX-FileCopyrightText: 2026 adecc Systemhaus GmbH
// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
#pragma once

#include <algorithm>
#include <cstddef>
#include <ranges>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace adecc::domain {
   /**
   \brief Non-owning byte partition of a line-oriented text buffer.
   \details The buffer must remain alive and unchanged while a block is used.
   */
   struct TextBlock {
      std::string_view svText;
      std::size_t uOffset {};
      };

   /**
   \brief Partition text at complete line boundaries.
   \details No per-record allocation or global counter. LF is the separator;
   CR remains part of a line until explicitly stripped by ForEachLine.
   Very long records may exceed the requested block size.
   \param svText Immutable source buffer.
   \param uTargetBytes Approximate block size, greater than zero.
   \returns Ordered, non-overlapping blocks covering the complete source.
   \throw std::invalid_argument Zero target size.
   */
   inline std::vector<TextBlock> PartitionLines(std::string_view svText,
                                                std::size_t uTargetBytes = 256 * 1024) {
      if(!uTargetBytes) throw std::invalid_argument("Zero text block size");
      std::vector<TextBlock> vecBlocks;
      std::size_t uBegin = 0;
      while(uBegin < svText.size()) {
         std::size_t uEnd = uBegin + std::min(uTargetBytes, svText.size() - uBegin);
         if(uEnd < svText.size() && svText[uEnd - 1] != '\n') {
            std::size_t const uNl = svText.find('\n', uEnd);
            uEnd = uNl == std::string_view::npos ? svText.size() : uNl + 1;
            }
         vecBlocks.push_back({svText.substr(uBegin, uEnd - uBegin), uBegin});
         uBegin = uEnd;
         }
      return vecBlocks;
      }

   /**
   \brief Count logical lines, including a final unterminated record.
   \param svText Source text.
   \returns Number of logical lines, without a phantom line after terminal LF.
   */
   inline std::size_t CountLines(std::string_view svText) noexcept {
      return static_cast<std::size_t>(std::ranges::count(svText, '\n')) +
         static_cast<std::size_t>(!svText.empty() && svText.back() != '\n');
      }

   /**
   \brief Visit logical lines without materializing a line index.
   \tparam StripCR Remove one trailing CR when true.
   \tparam F Callable accepting a line view.
   \param svText Source text or a complete-line block.
   \param aFunction Visitor invoked in source order.
   \throw Propagates visitor exceptions.
   */
   template<bool StripCR = true, class F>
   void ForEachLine(std::string_view svText, F&& aFunction) {
      while(!svText.empty()) {
         std::size_t const uNl = svText.find('\n');
         std::string_view svLine = svText.substr(0, uNl);
         if constexpr(StripCR) {
            if(!svLine.empty() && svLine.back() == '\r') svLine.remove_suffix(1);
            }
         aFunction(svLine);
         if(uNl == std::string_view::npos) break;
         svText.remove_prefix(uNl + 1);
         }
      }
   }
