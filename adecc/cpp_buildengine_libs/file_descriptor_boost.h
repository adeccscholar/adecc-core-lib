// SPDX-FileCopyrightText: 2026 adecc Systemhaus GmbH
// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
#pragma once

#include <boost/filesystem/path.hpp>
#include <boost/iostreams/device/file_descriptor.hpp>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <ios>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>

namespace adecc::buildengine {
   /**
   \brief Open a reusable binary input device.
   \details The caller owns the device and closes it before reuse.
   \param aSource Worker-local source.
   \param aPath Native Boost path.
   \throw std::exception Open failure.
   */
   // Boost 1.92 declares but does not define source::open(Path, mode).
   // The public file_descriptor base device defines the path overload inline
   // and preserves the native wide path. Explicit modes retain direction.
   inline void OpenBinarySource(boost::iostreams::file_descriptor& aSource,
                                boost::filesystem::path const& aPath) {
      aSource.open(aPath,std::ios::in|std::ios::binary);
      if(!aSource.is_open()) throw std::runtime_error("Input device not open");
      }

   /**
   \brief Read exactly the requested number of bytes.
   \details Short reads are retried; premature EOF is an error.
   \param aSource Open worker-local source.
   \param strTarget Destination buffer.
   \param uSize Expected file size.
   \throw std::length_error Unsupported buffer size.
   \throw std::runtime_error Premature EOF or invalid read count.
   */
   inline void ReadExactBytes(boost::iostreams::file_descriptor& aSource,
                              std::string& strTarget,std::size_t uSize) {
      if(uSize>strTarget.max_size() ||
         uSize>static_cast<std::size_t>(std::numeric_limits<std::streamsize>::max()))
         throw std::length_error("Input exceeds supported buffer size");
      strTarget.resize(uSize);
      std::size_t uOffset=0;
      while(uOffset<uSize) {
         auto const iRemaining=static_cast<std::streamsize>(std::min<std::size_t>(uSize-uOffset,16u*1024u*1024u));
         auto const iRead=aSource.read(strTarget.data()+uOffset,iRemaining);
         if(iRead<=0 || iRead>iRemaining) throw std::runtime_error("Incomplete file read");
         uOffset+=static_cast<std::size_t>(iRead);
         }
      }

   /**
   \brief Open a reusable binary output device, replacing existing content.
   \param aSink Worker-local sink.
   \param aPath Native Boost path.
   \throw std::exception Open failure.
   */
   inline void OpenBinarySink(boost::iostreams::file_descriptor& aSink,
                              boost::filesystem::path const& aPath) {
      aSink.open(aPath,std::ios::out|std::ios::binary|std::ios::trunc);
      if(!aSink.is_open()) throw std::runtime_error("Output device not open");
      }

   /**
   \brief Write all bytes directly through an open device.
   \param aSink Open worker-local sink.
   \param svBytes Serialized binary content.
   \throw std::length_error Unsupported buffer size.
   \throw std::runtime_error Incomplete write.
   \note Closing the device does not guarantee durable storage.
   */
   inline void WriteExactBytes(boost::iostreams::file_descriptor& aSink,
                               std::string_view svBytes) {
      if(svBytes.size()>static_cast<std::size_t>(std::numeric_limits<std::streamsize>::max()))
         throw std::length_error("Output exceeds supported buffer size");
      std::size_t uOffset=0;
      while(uOffset<svBytes.size()) {
         auto const iRemaining=static_cast<std::streamsize>(std::min<std::size_t>(svBytes.size()-uOffset,16u*1024u*1024u));
         auto const iWritten=aSink.write(svBytes.data()+uOffset,iRemaining);
         if(iWritten<=0 || iWritten>iRemaining) throw std::runtime_error("Incomplete file write");
         uOffset+=static_cast<std::size_t>(iWritten);
         }
      }

   /**
   \brief Determine input length on the open seekable device and rewind.
   \details Avoid a separate pathname metadata query. The caller must own
   an immutable regular file during reading.
   \param aSource Open binary input device.
   \returns File length in bytes.
   \throw std::length_error Unsupported length.
   \throw std::runtime_error Rewind failure.
   */
   inline std::size_t RewindAndGetSize(boost::iostreams::file_descriptor& aSource) {
      auto const iSize=static_cast<std::streamoff>(aSource.seek(0,std::ios::end));
      if(iSize<0 || static_cast<std::uintmax_t>(iSize)>std::numeric_limits<std::size_t>::max())
         throw std::length_error("Unsupported input length");
      if(aSource.seek(0,std::ios::beg)!=std::streampos(0))
         throw std::runtime_error("Input rewind failed");
      return static_cast<std::size_t>(iSize);
      }
   }
