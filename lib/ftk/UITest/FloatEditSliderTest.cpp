// SPDX-License-Identifier: BSD-3-Clause
// Copyright Contributors to the feather-tk project.

#include <ftk/UITest/FloatEditSliderTest.h>

#include <ftk/UI/App.h>
#include <ftk/UI/FloatEditSlider.h>
#include <ftk/UI/RowLayout.h>
#include <ftk/UI/Window.h>

#include <ftk/Core/Assert.h>
#include <ftk/Core/Format.h>

namespace ftk
{
    namespace ui_test
    {
        FloatEditSliderTest::FloatEditSliderTest(const std::shared_ptr<Context>& context) :
            ITest(context, "ftk::ui_test::FloatEditSliderTest")
        {}

        FloatEditSliderTest::~FloatEditSliderTest()
        {}

        std::shared_ptr<FloatEditSliderTest> FloatEditSliderTest::create(
            const std::shared_ptr<Context>& context)
        {
            return std::shared_ptr<FloatEditSliderTest>(new FloatEditSliderTest(context));
        }

        void FloatEditSliderTest::run()
        {
            {
                std::vector<std::string> argv;
                argv.push_back("FloatEditSliderTest");
                auto app = App::create(
                    _context,
                    argv,
                    "FloatEditSliderTest",
                    "Float edit slider test.");
                auto window = Window::create(_context, app, "FloatEditSliderTest");
                auto layout = VerticalLayout::create(_context, window);
                layout->setMarginRole(SizeRole::MarginLarge);
                window->show();
                app->tick();

                auto slider = FloatEditSlider::create(_context, layout);
                FTK_CHECK(slider->getModel());
                float value = 0.F;
                slider->setCallback([&value](float v) { value = v; });
                slider->setValue(.9F);
                app->tick();
                FTK_CHECK(.9F == slider->getValue());
                slider->setRange(0.F, .5F);
                app->tick();
                FTK_CHECK(RangeF(0.F, .5F) == slider->getRange());
                FTK_CHECK(.5F == slider->getValue());
                slider->setStep(.2F);
                FTK_CHECK(.2F == slider->getStep());
                slider->setLargeStep(.3F);
                FTK_CHECK(.3F == slider->getLargeStep());
                slider->setPrecision(3);
                FTK_CHECK(3 == slider->getPrecision());
                slider->setPrecision(2);
                slider->setDefault(0.F);
                FTK_CHECK(0.F == slider->getDefault());
                slider->setFont(FontType::Regular);
                FTK_CHECK(FontType::Regular == slider->getFont());
                slider->setFont(FontType::Mono);
            }

            // The slider gives way to the edit where there is no room for
            // one, unless it is asked to stay.
            {
                std::vector<std::string> argv;
                argv.push_back("FloatEditSliderTest");
                auto app = App::create(
                    _context,
                    argv,
                    "FloatEditSliderTest",
                    "Edit slider test.");
                auto window = Window::create(_context, app, "FloatEditSliderTest");
                auto layout = VerticalLayout::create(_context, window);
                auto slider = FloatEditSlider::create(_context, layout);
                slider->setDefault(0);
                window->show();
                window->layout(Size2I(640, 480));
                app->tick();
                FTK_CHECK(slider->isSliderOptional());
                FTK_CHECK(slider->hasPopupButton());
                const auto visible =
                    [slider]
                    {
                        int out = 0;
                        for (const auto& i : slider->getChildren().front()->getChildren())
                        {
                            out += i->isVisible(false) ? 1 : 0;
                        }
                        return out;
                    };
                FTK_CHECK(3 == visible());
                const int width = slider->getSizeHint().w;
                window->layout(Size2I(width, 480));
                app->tick();
                FTK_CHECK(2 == visible());
                // The same without it, so that it does not come and go.
                FTK_CHECK(width == slider->getSizeHint().w);
                window->layout(Size2I(640, 480));
                app->tick();
                FTK_CHECK(3 == visible());

                slider->setSliderOptional(false);
                slider->setSliderOptional(false);
                FTK_CHECK(!slider->isSliderOptional());
                window->layout(Size2I(640, 480));
                app->tick();
                FTK_CHECK(slider->getSizeHint().w > width);
                window->layout(Size2I(width, 480));
                app->tick();
                FTK_CHECK(3 == visible());

                slider->setPopupButton(false);
                FTK_CHECK(!slider->hasPopupButton());
                FTK_CHECK(2 == visible());
                slider->setPopupButton(true);
                FTK_CHECK(3 == visible());
            }
        }
    }
}
