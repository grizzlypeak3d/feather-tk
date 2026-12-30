// SPDX-License-Identifier: BSD-3-Clause
// Copyright Contributors to the feather-tk project.

#include <ftk/UITest/LineEditModelTest.h>

#include <ftk/UI/ClipboardSystem.h>
#include <ftk/UI/LineEditModel.h>

#include <ftk/Core/Assert.h>

namespace ftk
{
    namespace ui_test
    {
        LineEditModelTest::LineEditModelTest(const std::shared_ptr<Context>& context) :
            ITest(context, "ftk::ui_test::LineEditModelTest")
        {}

        LineEditModelTest::~LineEditModelTest()
        {}

        std::shared_ptr<LineEditModelTest> LineEditModelTest::create(
            const std::shared_ptr<Context>& context)
        {
            return std::shared_ptr<LineEditModelTest>(new LineEditModelTest(context));
        }
                
        void LineEditModelTest::run()
        {
            {
                auto model = LineEditModel::create(_context);
                std::string text = "abcdefghijklmnopqrstuvwxyz";
                model->setText(text);
                model->setText(text);
                FTK_CHECK(text == model->getText());

                std::string text2;
                auto observer = Observer<std::string>::create(
                    model->observeText(),
                    [&text2](const std::string& value)
                    {
                        text2 = value;
                    });
                FTK_CHECK(text2 == text);
                model->clearText();
                FTK_CHECK(text2 == std::string());
            }
            {
                auto model = LineEditModel::create(_context);
                FTK_CHECK(model->key(Key::A));
                FTK_CHECK(model->key(Key::A, static_cast<int>(commandKeyModifier)));
            }
            {
                // By word: the arrows with the word modifier go to the end
                // of the next word and the start of the one before, and
                // with Shift as well they extend the selection.
                const int word = static_cast<int>(wordKeyModifier);
                const int shift = static_cast<int>(KeyModifier::Shift);
                auto model = LineEditModel::create(_context);
                //              0    5    10   15
                model->setText("shot_010 final.exr");
                model->setCursor(0);
                model->key(Key::Right, word);
                FTK_CHECK(8 == model->getCursor());
                FTK_CHECK(!model->getSelection().isValid());
                model->key(Key::Right, word);
                FTK_CHECK(14 == model->getCursor());
                model->key(Key::Right, word);
                model->key(Key::Right, word);
                FTK_CHECK(18 == model->getCursor());
                model->key(Key::Left, word);
                FTK_CHECK(15 == model->getCursor());
                model->key(Key::Left, word | shift);
                FTK_CHECK(9 == model->getCursor());
                FTK_CHECK(LineEditSelection(15, 9) == model->getSelection());
                model->key(Key::Left, word | shift);
                FTK_CHECK(LineEditSelection(15, 0) == model->getSelection());
                // Without Shift the selection goes.
                model->key(Key::Right, word);
                FTK_CHECK(8 == model->getCursor());
                FTK_CHECK(!model->getSelection().isValid());

                // Backspace and Delete with the word modifier remove a
                // word, each as one undoable edit.
                model->setCursor(14);
                model->key(Key::Backspace, word);
                FTK_CHECK("shot_010 .exr" == model->getText());
                FTK_CHECK(9 == model->getCursor());
                model->key(Key::Delete, word);
                FTK_CHECK("shot_010 " == model->getText());
                model->undo();
                FTK_CHECK("shot_010 .exr" == model->getText());
                model->undo();
                FTK_CHECK("shot_010 final.exr" == model->getText());
                // With a selection they remove the selection, as without
                // the modifier.
                model->setSelection(LineEditSelection(0, 4));
                model->key(Key::Backspace, word);
                FTK_CHECK("_010 final.exr" == model->getText());

                // Read only text is moved through and not removed.
                model->setReadOnly(true);
                model->setCursor(0);
                model->key(Key::Right, word);
                FTK_CHECK(4 == model->getCursor());
                FTK_CHECK(!model->key(Key::Backspace, word));
                FTK_CHECK("_010 final.exr" == model->getText());
                model->setReadOnly(false);

                // Selecting the word at a position, with the cursor at its
                // end; between words it is the space or the mark.
                model->setText("shot_010 final.exr");
                model->selectWord(11);
                FTK_CHECK(LineEditSelection(9, 14) == model->getSelection());
                FTK_CHECK(14 == model->getCursor());
                model->selectWord(8);
                FTK_CHECK(LineEditSelection(8, 9) == model->getSelection());
                model->selectWord(100);
                FTK_CHECK(LineEditSelection(15, 18) == model->getSelection());
                model->clearText();
                model->selectWord(0);
                FTK_CHECK(!model->getSelection().isValid());
            }
        }
    }
}

