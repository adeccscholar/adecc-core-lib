// SPDX-FileCopyrightText: 2026 adecc Systemhaus GmbH
// SPDX-License-Identifier: LicenseRef-PolyForm-Noncommercial-1.0.0
#pragma once

#include <array>
#include <compare>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <format>
#include <stdexcept>
#include <string>
#include <string_view>

namespace adecc {

   /**
   \brief Platform-independent UUID value type.
   \details Stores 128 bits in canonical byte order. Accepts canonical
            hexadecimal text in either case and emits lowercase text.
            No UUID generation or external dependency is required.
   \note Nil is a value, not SQL NULL.
   */
   class uuid final {
   public:
      using value_type = std::uint8_t;
      using storage_type = std::array<value_type, 16>;
      static constexpr std::size_t binary_size = 16;
      static constexpr std::size_t string_size = 36;

   private:
      storage_type aData {};

      /** \brief Decodes a hexadecimal digit.
      \param chValue Input character.
      \returns Digit value or -1.
      */
      static constexpr int HexValue(char chValue) noexcept {
         if(chValue >= '0' && chValue <= '9') return chValue - '0';
         if(chValue >= 'a' && chValue <= 'f') return chValue - 'a' + 10;
         if(chValue >= 'A' && chValue <= 'F') return chValue - 'A' + 10;
         return -1;
         }

      /** \brief Parses canonical UUID text.
      \param svValue Input text.
      \returns Bytes in canonical order.
      \throw std::invalid_argument Malformed text.
      */
      static constexpr storage_type Parse(std::string_view svValue) {
         if(svValue.size() != string_size)
            throw std::invalid_argument{"Invalid UUID length"};
         if(svValue[8] != '-' || svValue[13] != '-' ||
            svValue[18] != '-' || svValue[23] != '-')
            throw std::invalid_argument{"Invalid UUID separators"};

         storage_type aResult {};
         std::size_t uPosition {};
         for(std::size_t uIndex {}; uIndex < binary_size; ++uIndex) {
            if(uPosition == 8 || uPosition == 13 ||
               uPosition == 18 || uPosition == 23)
               ++uPosition;
            int const iHigh = HexValue(svValue[uPosition++]);
            int const iLow = HexValue(svValue[uPosition++]);
            if(iHigh < 0 || iLow < 0)
               throw std::invalid_argument{"Invalid UUID hexadecimal digit"};
            aResult[uIndex] = static_cast<value_type>((iHigh << 4) | iLow);
            }
         return aResult;
         }

      /** \brief Checks a C string before forming a view.
      \param szValue Null-terminated input.
      \returns Input view.
      \throw std::invalid_argument Null pointer.
      */
      static constexpr std::string_view MakeView(char const* szValue) {
         if(!szValue) throw std::invalid_argument{"Null UUID string"};
         return std::string_view{szValue};
         }

   public:
      /** \brief Constructs the Nil UUID. */
      constexpr uuid() noexcept = default;
      /** \brief Copies a UUID. \param aValue Source UUID. */
      constexpr uuid(uuid const& aValue) noexcept = default;
      /** \brief Moves a UUID by value. \param aValue Source UUID. */
      constexpr uuid(uuid&& aValue) noexcept = default;
      /** \brief Constructs from canonical bytes. \param aValue Source bytes. */
      constexpr explicit uuid(storage_type const& aValue) noexcept
         : aData{aValue} {}
      /** \brief Constructs from canonical bytes. \param aValue Source bytes. */
      constexpr explicit uuid(storage_type&& aValue) noexcept
         : aData{aValue} {}
      /** \brief Parses text. \param svValue Source view.
      \throw std::invalid_argument Malformed UUID.
      */
      constexpr explicit uuid(std::string_view svValue)
         : aData{Parse(svValue)} {}
      /** \brief Parses text. \param strValue Source string.
      \throw std::invalid_argument Malformed UUID.
      */
      constexpr explicit uuid(std::string const& strValue)
         : uuid{std::string_view{strValue}} {}
      /** \brief Parses text without retaining the string.
      \param strValue Source string.
      \throw std::invalid_argument Malformed UUID.
      */
      constexpr explicit uuid(std::string&& strValue)
         : uuid{std::string_view{strValue}} {}
      /** \brief Parses a C string. \param szValue Source text.
      \throw std::invalid_argument Null or malformed input.
      */
      constexpr explicit uuid(char const* szValue)
         : uuid{MakeView(szValue)} {}
      constexpr ~uuid() noexcept = default;

      /** \brief Copies a UUID. \param aValue Source. \returns This object. */
      constexpr uuid& operator=(uuid const& aValue) noexcept = default;
      /** \brief Moves a UUID. \param aValue Source. \returns This object. */
      constexpr uuid& operator=(uuid&& aValue) noexcept = default;
      /** \brief Assigns bytes. \param aValue Source. \returns This object. */
      constexpr uuid& operator=(storage_type const& aValue) noexcept {
         aData = aValue;
         return *this;
         }
      /** \brief Assigns bytes. \param aValue Source. \returns This object. */
      constexpr uuid& operator=(storage_type&& aValue) noexcept {
         aData = aValue;
         return *this;
         }
      /** \brief Assigns parsed text.
      \param svValue Source view.
      \returns This object.
      \throw std::invalid_argument Malformed UUID.
      \post On failure the original value remains unchanged.
      */
      constexpr uuid& operator=(std::string_view svValue) {
         aData = Parse(svValue);
         return *this;
         }
      /** \brief Assigns text. \param strValue Source. \returns This object.
      \throw std::invalid_argument Malformed UUID.
      */
      constexpr uuid& operator=(std::string const& strValue) {
         return operator=(std::string_view{strValue});
         }
      /** \brief Assigns text. \param strValue Source. \returns This object.
      \throw std::invalid_argument Malformed UUID.
      */
      constexpr uuid& operator=(std::string&& strValue) {
         return operator=(std::string_view{strValue});
         }
      /** \brief Assigns text. \param szValue Source. \returns This object.
      \throw std::invalid_argument Null or malformed input.
      */
      constexpr uuid& operator=(char const* szValue) {
         return operator=(MakeView(szValue));
         }

      /** \brief Accesses bytes. \returns Canonical byte array. */
      [[nodiscard]] constexpr storage_type const& Bytes() const noexcept {
         return aData;
         }
      /** \brief Tests Nil. \returns Whether all bits are zero. */
      [[nodiscard]] constexpr bool IsNil() const noexcept {
         return aData == storage_type{};
         }
      /** \brief Tests Max. \returns Whether all bits are one. */
      [[nodiscard]] constexpr bool IsMax() const noexcept {
         for(value_type const uValue : aData) {
            if(uValue != 0xff) return false;
            }
         return true;
         }
      /** \brief Reads version bits. \returns Raw version field. */
      [[nodiscard]] constexpr unsigned int Version() const noexcept {
         return static_cast<unsigned int>(aData[6] >> 4);
         }
      /** \brief Tests RFC variant. \returns Whether the variant is 10 binary. */
      [[nodiscard]] constexpr bool HasRfcVariant() const noexcept {
         return (aData[8] & 0xc0) == 0x80;
         }

      /** \brief Produces canonical lowercase text without allocating.
      \tparam char_ty Character type.
      \returns Exactly 36 characters, without a terminator.
      */
      template<typename char_ty = char>
         requires (std::same_as<char_ty, char> || std::same_as<char_ty, wchar_t>)
      [[nodiscard]] constexpr std::array<char_ty, string_size> ToChars() const noexcept {
         constexpr std::string_view svHex{"0123456789abcdef"};
         std::array<char_ty, string_size> aResult{};
         std::size_t uPosition{};
         for(std::size_t uIndex{}; uIndex < binary_size; ++uIndex) {
            if(uIndex == 4 || uIndex == 6 || uIndex == 8 || uIndex == 10)
               aResult[uPosition++] = static_cast<char_ty>('-');
            aResult[uPosition++] = static_cast<char_ty>(svHex[aData[uIndex] >> 4]);
            aResult[uPosition++] = static_cast<char_ty>(svHex[aData[uIndex] & 0x0f]);
            }
         return aResult;
         }

      /** \brief Converts to canonical text.
      \returns Owning lowercase string.
      \throw std::bad_alloc Allocation failure.
      */
      [[nodiscard]] constexpr std::string toString() const {
         auto const aChars = ToChars();
         return std::string{aChars.data(), aChars.size()};
         }
      /** \brief Converts to string. \returns Canonical UUID text. */
      [[nodiscard]] constexpr operator std::string() const {
         return toString();
         }
      /** \brief Compares UUIDs in canonical byte order.
      \param aValue Other UUID.
      \returns Strong ordering.
      */
      [[nodiscard]] constexpr std::strong_ordering operator<=>(uuid const& aValue) const noexcept {
         return aData <=> aValue.aData;
         }
      /** \brief Compares UUIDs for equality.
      \param aValue Other UUID.
      \returns Whether all bytes match.
      */
      [[nodiscard]] constexpr bool operator==(uuid const& aValue) const noexcept {
         return aData == aValue.aData;
         }
      };

   static_assert(sizeof(uuid) == 16);
   }

namespace std {
   /** \brief Formats UUIDs using standard string-view formatting.
   \tparam char_ty Character type.
   */
   template<typename char_ty>
      requires (same_as<char_ty, char> || same_as<char_ty, wchar_t>)
   struct formatter<adecc::uuid, char_ty> : formatter<basic_string_view<char_ty>, char_ty> {
      /** \brief Formats the UUID without an intermediate allocation.
      \tparam context_ty Formatting context.
      \param aValue UUID.
      \param theContext Output context.
      \returns Output iterator.
      */
      template<typename context_ty>
      typename context_ty::iterator format(adecc::uuid const& aValue, context_ty& theContext) const {
         auto const aChars = aValue.template ToChars<char_ty>();
         return formatter<basic_string_view<char_ty>, char_ty>::format(
            basic_string_view<char_ty>{aChars.data(), aChars.size()}, theContext);
         }
      };
   }
