// SPDX-License-Identifier: BSD-3-Clause
// Copyright Contributors to the feather-tk project.

#include <ftk/UITest/IntEditSliderTest.h>

#include <ftk/UI/App.h>
#include <ftk/UI/IntEditSlider.h>
#include <ftk/UI/RowLayout.h>
#include <ftk/UI/Window.h>

#include <ftk/Core/Assert.h>
#include <ftk/Core/Format.h>

namespace ftk
{
    namespace ui_test
    {
        IntEditSliderTest::IntEditSliderTest(const std::shared_ptr<Context>& context) :
            ITest(context, "ftk::ui_test::IntEditSliderTest")
        {}

        IntEditSliderTest::~IntEditSliderTest()
        {}

        std::shared_ptr<IntEditSliderTest> IntEditSliderTest::create(
            const std::shared_ptr<Context>& context)
        {
            return std::shared_ptr<IntEditSliderTest>(new IntEditSliderTest(context));
        }
                
        void IntEditSliderTest::run()
        {
            {
                std::vector<std::string> argv;
                argv.push_back("IntEditSliderTest");
                auto app = App::create(
                    _context,
                    argv,
                    "IntEditSliderTest",
                    "Integer edit slider test.");
                auto window = Window::create(_context, app, "IntEditSliderTest");
                auto layout = VerticalLayout::create(_context, window);
                layout->setMarginRole(SizeRole::MarginLarge);
                window->show();
                app->tick();

                auto slider = IntEditSlider::create(_context, layout);
                FTK_CHECK(slider->getModel());
                int value = 0;
                slider->setCallback([&value](int v) { value = v; });
                slider->setValue(11);
                app->tick();
                FTK_CHECK(11 == slider->getValue());
                slider->setRange(0, 10);
                app->tick();
                FTK_CHECK(RangeI(0, 10) == slider->getRange());
                FTK_CHECK(10 == slider->getValue());
                slider->setStep(2);
                FTK_CHECK(2 == slider->getStep());
                slider->setLargeStep(3);
                FTK_CHECK(3 == slider->getLargeStep());
                slider->setDefault(0);
                FTK_CHECK(0 == slider->getDefault());
                slider->setFont(FontType::Regular);
                FTK_CHECK(FontType::Regular == slider->getFont());
                slider->setFont(FontType::Mono);
            }

            // The slider gives way to the edit where there is no room for
            // one, unless it is asked to stay.
            {
                std::vector<std::string> argv;
                argv.push_back("IntEditSliderTest");
                auto app = App::create(
                    _context,
                    argv,
                    "IntEditSliderTest",
                    "Edit slider test.");
                auto window = Window::create(_context, app, "IntEditSliderTest");
                auto layout = VerticalLayout::create(_context, window);
                auto slider = IntEditSlider::create(_context, layout);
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
