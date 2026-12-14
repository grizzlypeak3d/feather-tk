// SPDX-License-Identifier: BSD-3-Clause
// Copyright Contributors to the feather-tk project.

#include <ftk/CoreTest/RenderOptionsTest.h>

#include <ftk/Core/Assert.h>
#include <ftk/Core/Format.h>
#include <ftk/Core/RenderOptions.h>

namespace ftk
{
    namespace core_test
    {
        RenderOptionsTest::RenderOptionsTest(const std::shared_ptr<Context>& context) :
            ITest(context, "ftk::core_test::RenderOptionsTest")
        {}

        RenderOptionsTest::~RenderOptionsTest()
        {}

        std::shared_ptr<RenderOptionsTest> RenderOptionsTest::create(
            const std::shared_ptr<Context>& context)
        {
            return std::shared_ptr<RenderOptionsTest>(new RenderOptionsTest(context));
        }
        
        void RenderOptionsTest::run()
        {
            _enums();
            _operators();
        }
        
        void RenderOptionsTest::_enums()
        {
            FTK_TEST_ENUM(InputVideoLevels);
            FTK_TEST_ENUM(AlphaBlend);
            FTK_TEST_ENUM(ImageFilter);
        }
        
        void RenderOptionsTest::_operators()
        {
            {
                const ImageFilters a;
                ImageFilters b;
                FTK_CHECK(a == b);
                b.minify = ImageFilter::Nearest;
                FTK_CHECK(a != b);
            }
            {
                const ImageOptions a;
                ImageOptions b;
                FTK_CHECK(a == b);
                b.cache = false;
                FTK_CHECK(a != b);
            }
            {
                // What a shader samples the chroma planes with: the offset,
                // and the size of the luma plane when the picture is drawn
                // with its pixels showing.
                ImageInfo info(Size2I(100, 50), ImageType::YUV_422P_U8);
                ImageFilters filters;
                FTK_CHECK(V4F(.005F, 0.F, 0.F, 0.F) == getChromaSiting(info, filters));
                filters.magnify = ImageFilter::Nearest;
                FTK_CHECK(V4F(.005F, 0.F, 100.F, 50.F) == getChromaSiting(info, filters));
                info.chromaLocation = ChromaLocation::Center;
                FTK_CHECK(V4F(0.F, 0.F, 100.F, 50.F) == getChromaSiting(info, filters));
                info.type = ImageType::YUV_444P_U8;
                FTK_CHECK(V4F() == getChromaSiting(info, filters));
                info.type = ImageType::RGBA_U8;
                FTK_CHECK(V4F() == getChromaSiting(info, filters));
            }
        }
    }
}

