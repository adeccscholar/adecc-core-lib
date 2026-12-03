// SPDX-FileCopyrightText: 2026 adecc Systemhaus GmbH
// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
#pragma once

#include "parallel_file_io_tbb.h"
#include <boost/iostreams/device/mapped_file.hpp>
#include <cstring>

namespace adecc::buildengine {
   /**
   \brief Write serialized byte buffers into disjoint mapped file regions.
   \details Boost.Iostreams owns the mapping. oneTBB copies independent ranges;
   no stream or mapped-file object is concurrently mutated. Byte order is fixed
   by prefix offsets. A successful close does not guarantee durable storage.
   \pre The caller exclusively owns the target path and source buffers.
   \param aPath Output file.
   \param aBuffers Serialized byte buffers in output order.
   \throw std::length_error Total size exceeds the mapping size limit.
   \throw std::exception File creation, mapping or close failure.
   */
   inline void WriteMappedBuffers(std::filesystem::path const& aPath,
                                   std::span<std::string const> aBuffers) {
      std::vector<std::size_t> vecOffsets(aBuffers.size()+1);
      for(std::size_t uI=0;uI<aBuffers.size();++uI) {
         if(aBuffers[uI].size()>std::numeric_limits<std::size_t>::max()-vecOffsets[uI])
            throw std::length_error("Mapped output size overflow");
         vecOffsets[uI+1]=vecOffsets[uI]+aBuffers[uI].size();
         }
      std::size_t const uSize=vecOffsets.back();
      if(!uSize) {
         WriteOrderedBuffers(aPath,aBuffers);
         return;
         }
      if(uSize>static_cast<std::size_t>(std::numeric_limits<std::streamoff>::max()))
         throw std::length_error("Mapped output exceeds streamoff");
      // Explicit truncation ensures no stale trailing bytes even if an existing
      // output has a larger size. Boost creates the new mapping length.
      {
         std::ofstream aFile(aPath,std::ios::binary|std::ios::trunc);
         aFile.exceptions(std::ios::failbit|std::ios::badbit);
         aFile.close();
         }
      boost::iostreams::mapped_file_params aParams;
      aParams.path=aPath.string();
      aParams.flags=boost::iostreams::mapped_file::readwrite;
      aParams.new_file_size=static_cast<boost::iostreams::stream_offset>(uSize);
      boost::iostreams::mapped_file_sink aMapping(aParams);
      if(!aMapping.is_open() || aMapping.size()!=uSize)
         throw std::runtime_error("Unexpected output mapping size");
      char* const pData=aMapping.data();
      ParallelIndices(aBuffers.size(),[&](std::size_t uI) {
         auto const& strBuffer=aBuffers[uI];
         if(!strBuffer.empty())
            std::memcpy(pData+vecOffsets[uI],strBuffer.data(),strBuffer.size());
         });
      aMapping.close();
      }
   }
