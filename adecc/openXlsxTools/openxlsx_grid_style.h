// SPDX-FileCopyrightText: 2026 adecc Systemhaus GmbH
// SPDX-License-Identifier: LicenseRef-PolyForm-Noncommercial-1.0.0
#pragma once

#include <compare>
#include <cstdint>
#include <optional>
#include <cstddef>
#include <string>
#include <stdexcept>
#include <utility>
#include <vector>

namespace adecc::openxlsx_grid {

// All properties are optional: an unspecified property leaves existing
// font/fill settings untouched. These are appearance rules, not cell values.
struct RGB {
   std::uint8_t red = 0;
   std::uint8_t green = 0;
   std::uint8_t blue = 0;
   auto operator<=>(RGB const&) const = default;
};

struct ExcelCellStyle {
   std::optional<RGB> background;
   std::optional<RGB> foreground;
   std::optional<bool> bold;
   std::optional<bool> italic;
   // Custom OOXML format code (date, time, numeric, currency, etc.).
   // nullopt inherits the existing cell/column format.
   std::optional<std::string> number_format;

   [[nodiscard]] bool empty() const noexcept {
      return !background && !foreground && !bold && !italic && !number_format;
   }
   auto operator<=>(ExcelCellStyle const&) const = default;
};

/**
\brief Value-based Excel row formatting rule independent of OpenXLSX handles.
\details The column is zero-based relative to the selected GridRegion.
   Excel evaluates the rule against each row; sorting preserves the meaning
   because formatting follows cell values instead of original row indices.
*/
struct ExcelRowValueRule {
   std::size_t column{};
   std::string equals;
   ExcelCellStyle style;
};

// A portable value object. No OpenXLSX handles, row data, or backend calls.
// Header is fixed; row_pattern is evaluated dynamically by Excel using
// conditional formatting. A one-element pattern formats all rows alike.
class ExcelGridStyle {
public:
   ExcelGridStyle& header(ExcelCellStyle value) {
      header_ = std::move(value);
      return *this;
   }

   ExcelGridStyle& row_pattern(std::vector<ExcelCellStyle> values) {
      row_pattern_ = std::move(values);
      return *this;
   }

   /**
   \brief Adds a semantic row presentation rule.
   \details Format the complete row when the specified column equals the
      provided text. Does not constrain or inspect domain-specific statuses.
   \param uColumn Zero-based relative column index.
   \param strText Expected complete cell string.
   \param theStyle Appearance applied to matching rows.
   \returns This style builder.
   \throw std::invalid_argument For an empty match string.
   */
   ExcelGridStyle& row_when_equal(std::size_t const uColumn,
      std::string strText,ExcelCellStyle theStyle) {
      if(strText.empty())
         throw std::invalid_argument{"Excel row style match must not be empty"};
      value_rules_.push_back({uColumn,std::move(strText),std::move(theStyle)});
      return *this;
   }

   [[nodiscard]] std::vector<ExcelRowValueRule> const&
   value_rules() const noexcept {
      return value_rules_;
   }

   [[nodiscard]] ExcelCellStyle const& header_style() const noexcept {
      return header_;
   }

   [[nodiscard]] std::vector<ExcelCellStyle> const& row_styles() const noexcept {
      return row_pattern_;
   }

private:
   ExcelCellStyle header_;
   std::vector<ExcelCellStyle> row_pattern_;
   std::vector<ExcelRowValueRule> value_rules_;
};

} // namespace adecc::openxlsx_grid
