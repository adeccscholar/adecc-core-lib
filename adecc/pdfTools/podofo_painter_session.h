// SPDX-FileCopyrightText: 2026 adecc Systemhaus GmbH
// SPDX-License-Identifier: LicenseRef-PolyForm-Noncommercial-1.0.0
#pragma once

#include <podofo/podofo.h>

#include <stdexcept>

namespace adecc::podofo {

/**
\brief RAII ownership of the active PoDoFo painter/canvas interaction.
\details Prevents a PoDoFo painter from being destroyed with an unfinished
   drawing operation when an exception interrupts document generation.
   Application-level PDF saving remains explicitly controlled by the caller.
\note This adapter is independent of report content and page layout.
*/
class PainterSession final {
public:
   /**
   \brief Constructs a session without an active canvas.
   \details A canvas is explicitly selected with Begin().
   \param None No parameters.
   \returns A resource-owning session.
   \throw Nothing.
   */
   PainterSession()=default;

   PainterSession(PainterSession const&)=delete;
   PainterSession& operator=(PainterSession const&)=delete;
   PainterSession(PainterSession&&)=delete;
   PainterSession& operator=(PainterSession&&)=delete;

   /**
   \brief Finishes any active painter operation during scope cleanup.
   \details Destructors never throw; Save() is not called implicitly.
   \param None No parameters.
   \returns Nothing.
   \throw Nothing.
   */
   ~PainterSession() noexcept {
      try { Finish(); }
      catch(...) { /* Unwinding must not throw. Explicit Finish() reports errors. */ }
   }

   /**
   \brief Starts drawing on one page, finishing any previous page.
   \details The page must remain alive through the active drawing session.
   \param thePage Existing document-owned PDF page.
   \returns Nothing.
   \throw std::exception On invalid PoDoFo painter operations.
   \pre thePage belongs to a live PDF document.
   \post The page is the active canvas if no exception was thrown.
   */
   void Begin(PoDoFo::PdfPage& thePage) {
      Finish();
      thePainter.SetCanvas(thePage);
      bActive=true;
   }

   /**
   \brief Provides the active PoDoFo painter.
   \details Operations requiring an active canvas may be performed directly.
   \param None No parameters.
   \returns Mutable painter reference.
   \throw std::logic_error If no active page exists.
   */
   [[nodiscard]] PoDoFo::PdfPainter& Painter() {
      if(!bActive)
         throw std::logic_error{"PDF painter has no active page"};
      return thePainter;
   }

   /**
   \brief Finalizes the active drawing operation.
   \details Idempotent when no page is active, and explicit for error reporting.
   \param None No parameters.
   \returns Nothing.
   \throw std::exception On PoDoFo finalization failures.
   \post The session has no active drawing operation on success.
   */
   void Finish() {
      if(!bActive) return;
      thePainter.FinishDrawing();
      bActive=false;
   }

private:
   PoDoFo::PdfPainter thePainter;
   bool bActive{};
};

} // namespace adecc::podofo
