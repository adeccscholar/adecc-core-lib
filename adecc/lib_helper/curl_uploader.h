// SPDX-FileCopyrightText: 2026 adecc Systemhaus GmbH
// SPDX-License-Identifier: LicenseRef-PolyForm-Noncommercial-1.0.0
#pragma once

#include <curl/curl.h>
#include <algorithm>
#include <array>
#include <cstddef>
#include <exception>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace adecc::net {

/**
\brief Progress of a streamed HTTP file upload.
\details Byte counts are the current transfer values reported by libcurl.
*/
struct UploadProgress final {
   curl_off_t iUploadedBytes{};
   curl_off_t iTotalBytes{};
};

/**
\brief Performs authenticated HTTPS requests and streamed binary file uploads.
\details This transport has no knowledge of GitHub. Authentication headers
   belong to the caller, are never logged, and must not be persisted in XML.
   Callback errors are rethrown outside the C libcurl callback boundary.
*/
class CurlUploader final {
public:
   using ProgressCallback=std::function<bool(UploadProgress const&)>;

private:
   struct CurlCleanup final {
      void operator()(CURL* pCurl) const noexcept {
         if(pCurl) curl_easy_cleanup(pCurl);
      }
   };
   struct HeadersCleanup final {
      void operator()(curl_slist* pHeaders) const noexcept {
         if(pHeaders) curl_slist_free_all(pHeaders);
      }
   };
   struct TransferContext final {
      std::ifstream theInput;
      std::string strResponse;
      ProgressCallback const* pProgress{};
      std::exception_ptr pError;
      bool bCancelled{};
   };
   [[nodiscard]] static std::size_t Write(char* pData,std::size_t uSize,
      std::size_t uCount,void* pOpaque) noexcept {
      auto& theContext=*static_cast<TransferContext*>(pOpaque);
      try {
         if(uSize && uCount>std::numeric_limits<std::size_t>::max()/uSize)
            throw std::runtime_error{"HTTP response length overflow"};
         std::size_t const uBytes=uSize*uCount;
         if(uBytes>8U*1024U*1024U-theContext.strResponse.size())
            throw std::runtime_error{"HTTP response exceeds 8 MiB"};
         theContext.strResponse.append(pData,uBytes);
         return uBytes;
      }
      catch(...) {
         theContext.pError=std::current_exception();
         return 0U;
      }
   }
   [[nodiscard]] static std::size_t Read(char* pData,std::size_t uSize,
      std::size_t uCount,void* pOpaque) noexcept {
      auto& theContext=*static_cast<TransferContext*>(pOpaque);
      try {
         if(uSize && uCount>std::numeric_limits<std::size_t>::max()/uSize)
            throw std::runtime_error{"HTTP input length overflow"};
         std::size_t const uCapacity=uSize*uCount;
         theContext.theInput.read(pData,static_cast<std::streamsize>(
            std::min<std::size_t>(uCapacity,
               static_cast<std::size_t>(std::numeric_limits<std::streamsize>::max()))));
         if(theContext.theInput.bad())
            throw std::runtime_error{"Cannot read upload source"};
         return static_cast<std::size_t>(theContext.theInput.gcount());
      }
      catch(...) {
         theContext.pError=std::current_exception();
         return CURL_READFUNC_ABORT;
      }
   }
   [[nodiscard]] static int Progress(void* pOpaque,curl_off_t,curl_off_t,
      curl_off_t iTotal,curl_off_t iNow) noexcept {
      auto& theContext=*static_cast<TransferContext*>(pOpaque);
      try {
         if(theContext.pProgress &&
            !(*theContext.pProgress)(UploadProgress{iNow,iTotal})) {
            theContext.bCancelled=true;
            return 1;
         }
         return 0;
      }
      catch(...) {
         theContext.pError=std::current_exception();
         return 1;
      }
   }

   [[nodiscard]] static std::string Perform(
      std::string const& strUrl,std::string const& strMethod,
      std::vector<std::string> const& vecHeaders,
      std::filesystem::path const& theFile,
      ProgressCallback const* pProgress,
      std::string const& strJsonBody={}) {
      if(!strUrl.starts_with("https://"))
         throw std::invalid_argument{"Uploads require an HTTPS URL"};
      if(strMethod!="GET" && strMethod!="DELETE" && strMethod!="POST" &&
         strMethod!="PATCH")
         throw std::invalid_argument{"Unsupported HTTP upload method"};

      struct CurlEnvironment final {
         CurlEnvironment() {
            if(curl_global_init(CURL_GLOBAL_DEFAULT)!=CURLE_OK)
               throw std::runtime_error{"curl global initialization failed"};
         }
         ~CurlEnvironment() { curl_global_cleanup(); }
      };
      // The application is expected to create one transfer at a time.
      static CurlEnvironment theEnvironment;
      std::unique_ptr<CURL,CurlCleanup> pCurl{curl_easy_init()};
      if(!pCurl) throw std::runtime_error{"curl_easy_init failed"};
      std::unique_ptr<curl_slist,HeadersCleanup> pHeaders;
      curl_slist* pHeaderHead{};
      for(auto const& strHeader:vecHeaders) {
         if(strHeader.find('\r')!=std::string::npos ||
            strHeader.find('\n')!=std::string::npos)
            throw std::invalid_argument{"HTTP header contains invalid characters"};
         curl_slist* const pNew=curl_slist_append(pHeaderHead,strHeader.c_str());
         if(!pNew) {
            curl_slist_free_all(pHeaderHead);
            throw std::bad_alloc{};
         }
         pHeaderHead=pNew;
      }
      pHeaders.reset(pHeaderHead);
      auto const fnSet=[&](CURLoption const eOption,auto const aValue) {
         CURLcode const eResult=curl_easy_setopt(pCurl.get(),eOption,aValue);
         if(eResult!=CURLE_OK)
            throw std::runtime_error{std::format("curl option failed: {}",
               curl_easy_strerror(eResult))};
      };
      TransferContext theContext;
      std::array<char,CURL_ERROR_SIZE> arrError{};
      fnSet(CURLOPT_URL,strUrl.c_str());
      fnSet(CURLOPT_PROTOCOLS_STR,"https");
      fnSet(CURLOPT_REDIR_PROTOCOLS_STR,"https");
      fnSet(CURLOPT_SSL_VERIFYPEER,1L);
      fnSet(CURLOPT_SSL_VERIFYHOST,2L);
      #if defined(_WIN32)
      fnSet(CURLOPT_SSL_OPTIONS,CURLSSLOPT_NATIVE_CA);
      #endif
      fnSet(CURLOPT_FOLLOWLOCATION,0L);
      fnSet(CURLOPT_CONNECTTIMEOUT,30L);
      fnSet(CURLOPT_TIMEOUT,0L);
      fnSet(CURLOPT_NOSIGNAL,1L);
      fnSet(CURLOPT_USERAGENT,"adecc-BuildEngine-PackageManager/2");
      fnSet(CURLOPT_ERRORBUFFER,arrError.data());
      fnSet(CURLOPT_HTTPHEADER,pHeaders.get());
      fnSet(CURLOPT_WRITEFUNCTION,&CurlUploader::Write);
      fnSet(CURLOPT_WRITEDATA,&theContext);
      if(!theFile.empty()) {
         if(strMethod!="POST" || !std::filesystem::is_regular_file(theFile))
            throw std::invalid_argument{"POST upload requires an existing file"};
         std::uintmax_t const uFileBytes=std::filesystem::file_size(theFile);
         if(uFileBytes>static_cast<std::uintmax_t>(
            std::numeric_limits<curl_off_t>::max()))
            throw std::runtime_error{"Upload exceeds curl size limit"};
         theContext.theInput.open(theFile,std::ios::binary);
         if(!theContext.theInput)
            throw std::runtime_error{"Cannot open upload source"};
         fnSet(CURLOPT_POST,1L);
         fnSet(CURLOPT_POSTFIELDSIZE_LARGE,static_cast<curl_off_t>(uFileBytes));
         fnSet(CURLOPT_READFUNCTION,&CurlUploader::Read);
         fnSet(CURLOPT_READDATA,&theContext);
      }
      else if(strMethod=="DELETE")
         fnSet(CURLOPT_CUSTOMREQUEST,"DELETE");
      else if(strMethod=="PATCH") {
         fnSet(CURLOPT_CUSTOMREQUEST,"PATCH");
         fnSet(CURLOPT_POSTFIELDS,strJsonBody.c_str());
         fnSet(CURLOPT_POSTFIELDSIZE_LARGE,
            static_cast<curl_off_t>(strJsonBody.size()));
      }
      if(pProgress) {
         theContext.pProgress=pProgress;
         fnSet(CURLOPT_XFERINFOFUNCTION,&CurlUploader::Progress);
         fnSet(CURLOPT_XFERINFODATA,&theContext);
         fnSet(CURLOPT_NOPROGRESS,0L);
      }
      else fnSet(CURLOPT_NOPROGRESS,1L);
      CURLcode const eResult=curl_easy_perform(pCurl.get());
      if(theContext.pError) std::rethrow_exception(theContext.pError);
      if(theContext.bCancelled)
         throw std::runtime_error{"Upload cancelled"};
      if(eResult!=CURLE_OK)
         throw std::runtime_error{std::format(
            "HTTPS transfer failed: {}",arrError[0]?arrError.data():
            curl_easy_strerror(eResult))};
      long lStatus{};
      if(curl_easy_getinfo(pCurl.get(),CURLINFO_RESPONSE_CODE,&lStatus)!=CURLE_OK)
         throw std::runtime_error{"Cannot retrieve HTTP status"};
      if(lStatus<200L || lStatus>=300L)
         throw std::runtime_error{std::format("HTTP {}: {}",lStatus,
            theContext.strResponse.substr(0,2000))};
      return std::move(theContext.strResponse);
   }

public:
   /**
   \brief Fetches an HTTPS JSON response.
   \details The response must be smaller than 8 MiB.
   \param strUrl HTTPS resource URL.
   \param vecHeaders Caller-supplied request headers.
   \returns Raw response body.
   \throw std::exception On invalid inputs, HTTP failures and transport errors.
   */
   [[nodiscard]] std::string Get(std::string const& strUrl,
      std::vector<std::string> const& vecHeaders) const {
      return Perform(strUrl,"GET",vecHeaders,{},nullptr);
   }

   /**
   \brief Deletes a remote resource via HTTPS.
   \details Use only after the caller has confirmed a changed asset.
   \param strUrl HTTPS resource URL.
   \param vecHeaders Authenticated request headers.
   \returns Nothing.
   \throw std::exception On HTTP/transport failure.
   */
   void Delete(std::string const& strUrl,
      std::vector<std::string> const& vecHeaders) const {
      (void)Perform(strUrl,"DELETE",vecHeaders,{},nullptr);
   }

   /**
   \brief Sends a JSON PATCH to an HTTPS API.
   \details Intended for setting metadata after a binary upload; no credentials
      are retained beyond the call.
   \param strUrl HTTPS resource URL.
   \param strJsonBody JSON request body, already serialized by the caller.
   \param vecHeaders Authenticated request headers.
   \returns Raw API response.
   \throw std::exception On HTTP/transport failure.
   */
   [[nodiscard]] std::string PatchJson(std::string const& strUrl,
      std::string const& strJsonBody,
      std::vector<std::string> const& vecHeaders) const {
      return Perform(strUrl,"PATCH",vecHeaders,{},nullptr,strJsonBody);
   }

   /**
   \brief Streams an existing file to an HTTPS endpoint using POST.
   \details The file is never loaded into memory, and libcurl publishes actual
      uploaded byte counts through fnProgress.
   \param strUrl HTTPS upload URL.
   \param theFile Existing local file.
   \param vecHeaders Authenticated request headers, including Content-Type.
   \param fnProgress Optional cancellation and transfer progress callback.
   \returns Response body from the server.
   \throw std::exception On HTTP/transport, file, or callback errors.
   */
   [[nodiscard]] std::string UploadFile(std::string const& strUrl,
      std::filesystem::path const& theFile,
      std::vector<std::string> const& vecHeaders,
      ProgressCallback const& fnProgress={}) const {
      return Perform(strUrl,"POST",vecHeaders,theFile,
         fnProgress?&fnProgress:nullptr);
   }
};

} // namespace adecc::net
