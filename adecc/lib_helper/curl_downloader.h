// SPDX-FileCopyrightText: 2026 adecc Systemhaus GmbH
// SPDX-License-Identifier: LicenseRef-PolyForm-Noncommercial-1.0.0
#pragma once
#include "curl_client.h"
#include <optional>
#include <functional>
#include <string>
#include <string_view>
#include <filesystem>

namespace adecc::net {

/**
\brief Compatibility download progress representation.
\details Retains the existing API while CurlClient owns libcurl operations.
*/
struct DownloadProgress final {
   curl_off_t iDownloadedBytes{};
   std::optional<curl_off_t> iTotalBytes;
};

/**
\brief Compatibility facade for the unified CurlClient.
\details New callers may use CurlClient directly.
*/
class CurlDownloader final {
public:
   using ProgressCallback=std::function<bool(DownloadProgress const&)>;

private:
   CurlClient theClient;

public:
   void DownloadFile(std::string_view svUrl,
      std::filesystem::path const& thePath) {
      theClient.DownloadFile(std::string{svUrl},thePath,true);
   }
   void DownloadFile(std::string_view svUrl,
      std::filesystem::path const& thePath,
      ProgressCallback const& fnProgress) {
      if(!fnProgress) throw std::invalid_argument{"Progress callback required"};
      theClient.DownloadFile(std::string{svUrl},thePath,true,
         [&](curl_off_t iCurrent,curl_off_t iTotal) {
            return fnProgress({iCurrent,iTotal>0 ?
               std::optional<curl_off_t>{iTotal}:std::nullopt});
         });
   }
   [[nodiscard]] std::string GetString(std::string_view svUrl,
      bool bAllowHttp=false) {
      return theClient.GetString(std::string{svUrl},bAllowHttp);
   }
};

} // namespace adecc::net
