// SPDX-License-Identifier: BSD-3-Clause
// Copyright Contributors to the feather-tk project.

#pragma once

#include <ftk/GL/Export.h>
#include <ftk/Core/RenderOptions.h>

#include <memory>
#include <string>

namespace ftk
{
    namespace gl
    {
        //! \name Utility
        ///@{

        //! Get the major version number from an OpenGL version string.
        FTK_GL_API int getMajorVersion(const std::string&);

        //! Get whether the current context has an extension, e.g.
        //! "GL_EXT_color_buffer_float". The answer is kept after the first
        //! question: the extensions are the driver's, not the context's.
        FTK_GL_API bool hasExtension(const std::string&);

        //! Get whether the current context is rendered in software: Mesa's
        //! llvmpipe or softpipe. Some paths that a GPU driver makes free are
        //! serial copies on the CPU there, and are done another way. The
        //! answer is kept after the first question, as with hasExtension().
        FTK_GL_API bool isSoftwareRenderer();

        //! Get whether three channel images are uploaded as four channel
        //! textures, widened as they are copied in, rather than handed to
        //! the driver as three.
        //!
        //! Which is faster depends on the driver. Apple's widens three
        //! channels itself, slowly, on the CPU: a 6K RGB PNG sequence played
        //! at 33 frames a second widened and 15 not (M1 Max). NVIDIA's takes
        //! three channels cheaply and widening only adds a pass: 37 widened
        //! and 91 not (RTX A4000, Windows), as OpenUTV found on an RTX 4090.
        //! So everything but NVIDIA widens; AMD and Intel have not been
        //! measured. FTK_GL_WIDEN_RGB=0 or 1 decides instead. The answer is
        //! kept after the first question, as with isSoftwareRenderer().
        FTK_GL_API bool isRGBWidened();

        //! Get the largest width and height a texture can have. Until a
        //! context has been made to ask, this is what most GPUs have.
        FTK_GL_API int getMaxTextureSize();

        //! Get the glReadPixels format.
        FTK_GL_API unsigned int getReadPixelsFormat(ImageType);

        //! Get the glReadPixels type.
        FTK_GL_API unsigned int getReadPixelsType(ImageType);

        //! Set the alpha blending.
        FTK_GL_API void setAlphaBlend(AlphaBlend);

        //! Set whether an OpenGL capability is enabled and restore it to the
        //! previous value when finished.
        class FTK_GL_API_TYPE SetAndRestore
        {
        public:
            FTK_GL_API SetAndRestore(unsigned int, bool);

            FTK_GL_API ~SetAndRestore();

        private:
            FTK_PRIVATE();
        };

        //! Save the OpenGL state a widget is likely to change, and put it back
        //! when finished.
        //!
        //! The renderer sets some state once for the whole frame and leaves it:
        //! blending is enabled in begin() and the primitives only ever set the
        //! blend function. A widget that draws its own OpenGL and does not put
        //! things back therefore breaks the widgets drawn after it -- turning
        //! blending off draws every glyph that follows as a solid box, which is
        //! not a failure anyone traces back to the widget that caused it.
        //!
        //! Covers blending and its function, the depth test and its write mask,
        //! face culling, the scissor test, and the program point size. Reading
        //! state back is not free, so this is one call at the top of a draw
        //! rather than something to sprinkle about; SetAndRestore is the finer
        //! tool when only one capability is in question.
        class FTK_GL_API_TYPE StateSave
        {
        public:
            FTK_GL_API StateSave();

            FTK_GL_API ~StateSave();

        private:
            FTK_PRIVATE();
        };

        //! Get an OpenGL error label.
        FTK_GL_API std::string getErrorLabel(unsigned int);
        
        ///@}
    }
}
