// SPDX-License-Identifier: BSD-3-Clause
// Copyright Contributors to the feather-tk project.

#pragma once

#include <ftk/Core/Export.h>
#include <ftk/Core/Memory.h>
#include <ftk/Core/Range.h>
#include <ftk/Core/Util.h>
#include <ftk/Core/Vector.h>

#include <iostream>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>

namespace ftk
{
    //! \name Images
    ///@{

    //! Image types.
    enum class FTK_CORE_API_TYPE ImageType
    {
        None,

        L_U8,
        L_U16,
        L_U32,
        L_F16,
        L_F32,

        LA_U8,
        LA_U16,
        LA_U32,
        LA_F16,
        LA_F32,

        RGB_U8,
        RGB_U10,
        RGB_U16,
        RGB_U32,
        RGB_F16,
        RGB_F32,

        RGBA_U8,
        RGBA_U16,
        RGBA_U32,
        RGBA_F16,
        RGBA_F32,

        YUV_420P_U8,
        YUV_422P_U8,
        YUV_444P_U8,

        YUV_420P_U16,
        YUV_422P_U16,
        YUV_444P_U16,

        YUV_420SP_U8,   //!< Semi-planar 4:2:0 8-bit (e.g. hardware-decoded NV12)
        YUV_420SP_U16,  //!< Semi-planar 4:2:0 16-bit (e.g. hardware-decoded P010)

        //! Planar three channel half float: red, then green, then blue, each
        //! its own plane.
        //!
        //! The same bytes as RGB_F16 in a different order, uploaded as three
        //! single channel textures rather than one three channel one. There
        //! is no three channel half format on Metal, so a RGB_F16 texture is
        //! backed by a four channel one and every upload of it is widened by
        //! the driver; three single channel textures are each a format that
        //! does exist, so nothing is widened.
        //!
        //! Added at the end deliberately: the shaders carry these values as
        //! literals, so inserting one anywhere else renumbers them.
        RGB_F16_P,

        Count,
        First = None
    };
    FTK_ENUM(FTK_CORE_API, ImageType);

    //! Get the number of channels for the given image type.
    FTK_CORE_API int getChannelCount(ImageType);

    //! Get the bit-depth for the given image type.
    FTK_CORE_API int getBitDepth(ImageType);

    //! Get the interleaved equivalent of a planar image type.
    //!
    //! RGB_F16_P is how this renderer holds a three channel half image, not
    //! anything the file said, so it reports as the RGB_F16 it is. Every
    //! other type describes what the file has -- the planar YUV ones
    //! included, which are planar because the picture is -- and comes back
    //! unchanged.
    //!
    //! For showing a type to someone. What the renderer does with an image
    //! should use the type itself.
    FTK_CORE_API ImageType getInterleavedType(ImageType);

    //! Video levels.
    enum class FTK_CORE_API_TYPE VideoLevels
    {
        FullRange,
        LegalRange,

        Count,
        First = FullRange
    };
    FTK_ENUM(FTK_CORE_API, VideoLevels);

    //! YUV coefficients.
    enum class FTK_CORE_API_TYPE YUVCoefficients
    {
        REC709,
        BT2020,
        BT601,

        Count,
        First = REC709
    };
    FTK_ENUM(FTK_CORE_API, YUVCoefficients);

    //! Get YUV coefficients.
    FTK_CORE_API V4F getYUVCoefficients(YUVCoefficients);

    //! Where the chroma samples of the 4:2:2 and 4:2:0 YUV types sit against
    //! the luma samples.
    enum class FTK_CORE_API_TYPE ChromaLocation
    {
        //! On the left luma sample of each pair across, and for 4:2:0 half
        //! way between the two rows. What 4:2:2 video is, and 4:2:0 H.264,
        //! HEVC and AV1 unless they say otherwise.
        Left,
        //! Half way between the luma samples, across and down: JPEG and
        //! MPEG-1.
        Center,
        //! On the top left luma sample of each four: BT.2020 4:2:0.
        TopLeft,

        Count,
        First = Left
    };
    FTK_ENUM(FTK_CORE_API, ChromaLocation);

    //! Image mirroring.
    struct FTK_CORE_API_TYPE ImageMirror
    {
        ImageMirror() = default;
        constexpr ImageMirror(bool x, bool y);

        //! Whether the image is mirrored horizontally: each row is stored right
        //! to left.
        bool x = false;
        //! Whether the image is mirrored vertically: the rows are stored top
        //! down. By default they are stored bottom up, the first row in memory
        //! being the bottom of the image.
        bool y = false;

        constexpr bool operator == (const ImageMirror&) const = default;
    };

    //! Image data layout.
    struct FTK_CORE_API_TYPE ImageLayout
    {
        ImageLayout() = default;
        ImageLayout(
            const ImageMirror& mirror,
            int                alignment = 1,
            Endian             endian    = getEndian());

        //! How the data is mirrored.
        ImageMirror mirror;
        //! The row alignment, in bytes: each row of data is padded to a multiple
        //! of it. The planar YUV types are not padded.
        int         alignment = 1;
        //! The byte order of samples larger than a byte. The default is the
        //! machine's own.
        Endian      endian    = getEndian();

        constexpr bool operator == (const ImageLayout&) const = default;
    };

    //! Image information.
    struct FTK_CORE_API_TYPE ImageInfo
    {
        ImageInfo() = default;
        ImageInfo(const Size2I&, ImageType);
        ImageInfo(int w, int h, ImageType);

        //! The image name, such as the name of the layer it was read from.
        std::string     name             = "Default";
        //! The size, in pixels.
        Size2I          size;
        //! The pixel type. The information is not valid while it is None.
        ImageType       type             = ImageType::None;
        //! The pixel aspect ratio: the width of a pixel over its height.
        float           pixelAspectRatio = 1.F;
        //! The range the samples use. The renderers expand legal range to full,
        //! unless ImageOptions::videoLevels says otherwise.
        VideoLevels     videoLevels      = VideoLevels::FullRange;
        //! The coefficients the YUV types are converted to RGB with.
        YUVCoefficients yuvCoefficients  = YUVCoefficients::REC709;
        //! Where the chroma samples of the 4:2:2 and 4:2:0 YUV types sit.
        //! The renderers sample the chroma planes there; see
        //! getChromaOffset().
        ChromaLocation  chromaLocation   = ChromaLocation::Left;
        //! The bits in each sample when fewer than the type holds: 10 or
        //! 12-bit video kept in 16-bit words with its value in the low
        //! bits, as decoders hand it over. Zero is the type's own depth.
        //! The renderers scale such samples up; see getSampleScale().
        int             depth            = 0;
        //! The data layout: mirroring, row alignment, and byte order.
        ImageLayout     layout;

        //! Is the information valid?
        bool isValid() const;
                
        //! Get the aspect ratio.
        float getAspect() const;

        //! Get the number of bytes used to store an image.
        FTK_CORE_API size_t getByteCount() const;

        bool operator == (const ImageInfo&) const = default;
    };

    //! Get what a normalized sample of an image is multiplied by to reach
    //! full scale: one, unless the image keeps fewer bits in its words than
    //! the type holds (ImageInfo::depth), as 12-bit video in 16-bit words
    //! does, whose full scale is 4095 of 65535.
    FTK_CORE_API float getSampleScale(const ImageInfo&);

    //! Get how many luma samples there are to a chroma sample, across and
    //! down: two and two for the 4:2:0 types, two and one for 4:2:2, and
    //! one and one for everything else.
    FTK_CORE_API Size2I getChromaSubsampling(ImageType);

    //! Get where the chroma planes of an image are sampled, as an offset
    //! from the texture coordinate the luma is sampled at. A chroma plane
    //! stretched over the picture puts each sample half way between its
    //! luma samples, so chroma that sits on a luma sample
    //! (ImageInfo::chromaLocation) is sampled half a luma sample further
    //! on. The offset is in the image as it is stored, so it follows the
    //! mirroring. Zero for types that are not subsampled.
    FTK_CORE_API V2F getChromaOffset(const ImageInfo&);

    //! Get an image information label.
    FTK_CORE_API std::string getLabel(const ImageInfo&);

    //! Image tags.
    typedef std::map<std::string, std::string> ImageTags;

    //! Image.
    class FTK_CORE_API_TYPE Image : public std::enable_shared_from_this<Image>
    {
        FTK_NON_COPYABLE(Image);

    protected:
        Image(const ImageInfo&, uint8_t* externalData = nullptr);
        Image(
            const ImageInfo&,
            uintptr_t textureHandle,
            const std::function<void(uintptr_t)>& release);

    public:
        FTK_CORE_API ~Image();

        //! Create a new image.
        FTK_CORE_API static std::shared_ptr<Image> create(const ImageInfo&);

        //! Create a new image.
        FTK_CORE_API static std::shared_ptr<Image> create(const ImageInfo&, uint8_t* externalData);

        //! Create a new image.
        FTK_CORE_API static std::shared_ptr<Image> create(const Size2I&, ImageType);

        //! Create a new image.
        FTK_CORE_API static std::shared_ptr<Image> create(int w, int h, ImageType);

        //! \name Textures
        //! An image whose pixels are already on the GPU: a decoder's
        //! surface, a browser's video frame. What the handle is belongs to
        //! whoever made it and the renderer that draws it; for the OpenGL
        //! renderer it is a texture name. There is no data, and the byte
        //! count is what the pixels would take, so a cache budgets the
        //! image like any other. The release runs when the image is
        //! destroyed, on whatever thread that happens.
        ///@{

        FTK_CORE_API static std::shared_ptr<Image> create(
            const ImageInfo&,
            uintptr_t textureHandle,
            const std::function<void(uintptr_t)>& release);

        //! Get the texture handle, or zero when the pixels are in memory.
        uintptr_t getTextureHandle() const;

        ///@}

        //! Get the image information.
        const ImageInfo& getInfo() const;
            
        //! Get the image size.
        const Size2I& getSize() const;

        //! Get the image width.
        int getWidth() const;

        //! Get the image height.
        int getHeight() const;

        //! Get the aspect ratio.
        float getAspect() const;

        //! Get the image type.
        ImageType getType() const;

        //! Is the image valid?
        bool isValid() const;

        //! Get the image tags.
        const ImageTags& getTags() const;

        //! Set the image tags.
        FTK_CORE_API void setTags(const ImageTags&);

        //! Get the number of bytes used to store the image data.
        FTK_CORE_API size_t getByteCount() const;

        //! Get the image data.
        const uint8_t* getData() const;

        //! Get the image data.
        uint8_t* getData();

        //! Zero the image data.
        FTK_CORE_API void zero();

        //! Get the number of objects currenty instantiated.
        FTK_CORE_API static size_t getObjectCount();

        //! Get the total number of bytes currently used.
        FTK_CORE_API static size_t getTotalByteCount();

        //! \name Buffer Pool
        //! Image data freed is kept and handed out again to an image of the
        //! same size, which saves unmapping it and faulting in new pages.
        //! It is only kept while the images alive and the data kept stay
        //! within the maximum, so the kept data is room the live images have
        //! given up rather than memory on top of theirs. Only large images
        //! are kept. The maximum is zero, which keeps nothing, until it is
        //! set.
        ///@{

        //! Set the maximum bytes of live images and kept data. Lowering it
        //! frees kept data to fit.
        FTK_CORE_API static void setBufferPoolMax(size_t);

        //! Get the maximum bytes of live images and kept data.
        FTK_CORE_API static size_t getBufferPoolMax();

        //! Get the number of bytes kept.
        FTK_CORE_API static size_t getBufferPoolByteCount();

        //! Free the kept data.
        FTK_CORE_API static void clearBufferPool();

        ///@}

    private:
        ImageInfo _info;
        ImageTags _tags;
        size_t    _byteCount    = 0;
        uint8_t*  _data         = nullptr;
        bool      _externalData = false;
        uintptr_t _textureHandle = 0;
        std::function<void(uintptr_t)> _release;
    };

    //! Widen a row of a three channel image to four channels, the fourth
    //! opaque: what a GPU keeps RGB as, done once in the copy made anyway
    //! rather than by a driver in a pass of its own. For RGB_U8, RGB_U16,
    //! RGB_F16 and RGB_F32; any other type is left alone.
    FTK_CORE_API void widenRGB(ImageType, const uint8_t* src, uint8_t* dst, int width);

    FTK_CORE_API void to_json(nlohmann::json&, const ImageMirror&);

    FTK_CORE_API void from_json(const nlohmann::json&, ImageMirror&);

    ///@}
}

#include <ftk/Core/ImageInline.h>

