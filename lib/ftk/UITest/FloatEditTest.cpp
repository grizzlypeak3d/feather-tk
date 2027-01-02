// SPDX-License-Identifier: BSD-3-Clause
// Copyright Contributors to the feather-tk project.

#include <ftk/UITest/FloatEditTest.h>

#include <ftk/UI/App.h>
#include <ftk/UI/FloatEdit.h>
#include <ftk/UI/RowLayout.h>
#include <ftk/UI/Window.h>

#include <ftk/Core/Assert.h>
#include <ftk/Core/Format.h>

namespace ftk
{
    namespace ui_test
    {
        FloatEditTest::FloatEditTest(const std::shared_ptr<Context>& context) :
            ITest(context, "ftk::ui_test::FloatEditTest")
        {}

        FloatEditTest::~FloatEditTest()
        {}

        std::shared_ptr<FloatEditTest> FloatEditTest::create(
            const std::shared_ptr<Context>& context)
        {
            return std::shared_ptr<FloatEditTest>(new FloatEditTest(context));
        }

        void FloatEditTest::run()
        {
            {
                std::vector<std::string> argv;
                argv.push_back("FloatEditTest");
                auto app = App::create(
                    _context,
                    argv,
                    "FloatEditTest",
                    "Float edit test.");
                auto window = Window::create(_context, app, "FloatEditTest");
                auto layout = VerticalLayout::create(_context, window);
                layout->setMarginRole(SizeRole::MarginLarge);
                window->show();
                app->tick();

                auto edit = FloatEdit::create(_context, layout);
                FTK_CHECK(edit->getModel());
                float value = 0.F;
                edit->setCallback([&value](float v) { value = v; });
                edit->setValue(.9F);
                app->tick();
                FTK_CHECK(.9F == edit->getValue());
                edit->setRange(0.F, .5F);
                app->tick();
                FTK_CHECK(RangeF(0.F, .5F) == edit->getRange());
                FTK_CHECK(.5F == edit->getValue());
                edit->setStep(.2F);
                FTK_CHECK(.2F == edit->getStep());
                edit->setLargeStep(.3F);
                FTK_CHECK(.3F == edit->getLargeStep());
                edit->setPrecision(3);
                edit->setPrecision(3);
                FTK_CHECK(3 == edit->getPrecision());
                edit->setPrecision(2);
                edit->setFont(FontType::Regular);
                FTK_CHECK(FontType::Regular == edit->getFont());
                edit->setFont(FontType::Mono);

                // The field is as wide as its format while the range fits
                // in it, and wider for a range whose ends are longer, or
                // that are written to more places: a number that did not
                // fit was cut off.
                edit->setRange(0.F, 1.F);
                app->tick();
                const int w = edit->getSizeHint().w;
                FTK_CHECK("00000.00" == edit->getFormat());
                edit->setRange(0.F, 99999.F);
                app->tick();
                FTK_CHECK(w == edit->getSizeHint().w);
                edit->setRange(0.F, 10000000000.F);
                app->tick();
                const int wide = edit->getSizeHint().w;
                FTK_CHECK(wide > w);
                edit->setRange(0.F, 1.F);
                app->tick();
                FTK_CHECK(w == edit->getSizeHint().w);
                edit->setPrecision(9);
                app->tick();
                FTK_CHECK(edit->getSizeHint().w > w);
                edit->setPrecision(2);
                app->tick();
                FTK_CHECK(w == edit->getSizeHint().w);
                // A format of its own is kept, and still made room in.
                edit->setFormat("000.0");
                app->tick();
                FTK_CHECK(edit->getSizeHint().w < w);
                FTK_CHECK("000.0" == edit->getFormat());
            }
        }
    }
}

