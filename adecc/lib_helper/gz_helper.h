
#pragma once

#include <array>
#include <cstddef>
#include <filesystem>
#include <iterator>
#include <memory>
#include <ranges>
#include <stdexcept>
#include <string>
#include <utility>

#include <zlib.h>

namespace adecc {

class JsonlGzRange : public std::ranges::view_interface<JsonlGzRange> {
private:
   struct GzCloser {
      void operator()(gzFile pFile) const noexcept {
         if (pFile != nullptr) {
            gzclose(pFile);
            }
         }
      };

   using FileHandle = std::unique_ptr<std::remove_pointer_t<gzFile>, GzCloser>;

   FileHandle theFile;
   std::array<char, 64 * 1024> arrBuffer{};
   std::size_t uPosition = 0;
   std::size_t uAvailable = 0;

   bool ReadLine(std::string& strLine) {
      strLine.clear();

      while (true) {
         if (uPosition == uAvailable) {
            int const iRead = gzread(theFile.get(), arrBuffer.data(), static_cast<unsigned>(arrBuffer.size()));

            if (iRead < 0) {
               int iError = Z_OK;
               char const* szError = gzerror(theFile.get(), &iError);
               throw std::runtime_error { szError };
               }

            if (iRead == 0) {
               return !strLine.empty();
               }

            uPosition = 0;
            uAvailable = static_cast<std::size_t>(iRead);
            }

         char const ch = arrBuffer[uPosition++];

         if (ch == '\n') {
            if (!strLine.empty() && strLine.back() == '\r') {
               strLine.pop_back();
               }
            return true;
            }

         strLine.push_back(ch);
         }
      }

public:
   explicit JsonlGzRange(std::filesystem::path const& thePath): theFile{gzopen(thePath.string().c_str(), "rb")} {
      if (!theFile) {
         throw std::runtime_error { "Cannot open gzip file" };
         }
      }

   JsonlGzRange(JsonlGzRange const&) = delete;
   JsonlGzRange& operator=(JsonlGzRange const&) = delete;
   JsonlGzRange(JsonlGzRange&&) = default;
   JsonlGzRange& operator=(JsonlGzRange&&) = default;

   class Iterator {
   private:
      JsonlGzRange* pRange = nullptr;
      std::string strLine;

   public:
      using iterator_concept = std::input_iterator_tag;
      using value_type = std::string;
      using difference_type = std::ptrdiff_t;

      Iterator() = default;

      explicit Iterator(JsonlGzRange& theRange)
         : pRange{&theRange} {
         ++*this;
         }

      std::string const& operator*() const noexcept {
         return strLine;
         }

      Iterator& operator++() {
         if (pRange != nullptr && !pRange->ReadLine(strLine)) {
            pRange = nullptr;
            }

         return *this;
         }

      void operator++(int) {
         ++*this;
         }

      bool operator==(std::default_sentinel_t) const noexcept {
         return pRange == nullptr;
         }
   };

   Iterator begin() {
      return Iterator{*this};
      }

   std::default_sentinel_t end() const noexcept {
      return {};
      }
};

static_assert(std::ranges::input_range<JsonlGzRange>);
static_assert(std::ranges::view<JsonlGzRange>);

} // end of namespace