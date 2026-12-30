// SPDX-License-Identifier: BSD-3-Clause
// Copyright Contributors to the feather-tk project.

#include <ftk/UI/TextEditPrivate.h>

#include <ftk/UI/App.h>
#include <ftk/UI/ClipboardSystem.h>
#include <ftk/UI/DrawUtil.h>
#include <ftk/UI/IWindow.h>
#include <ftk/UI/LayoutUtil.h>
#include <ftk/UI/Menu.h>
#include <ftk/UI/ScrollArea.h>

#include <ftk/Core/Format.h>
#include <ftk/Core/RenderUtil.h>

#include <optional>

namespace ftk
{
    struct TextEditWidget::Private
    {
        TextEditOptions options;
        std::shared_ptr<TextEditModel> model;
        std::shared_ptr<FontSystem> fontSystem;
        std::function<void(const std::vector<std::string>&)> callback;
        std::function<void(bool)> focusCallback;

        TextEditPos cursorStart;
        bool multiClick = false;
        bool cursorVisible = false;
        std::chrono::steady_clock::time_point cursorTimer;
        V2I autoScroll;
        std::chrono::steady_clock::time_point autoScrollTimer;
        TextEditSelection selection;
        MouseButton mousePress = MouseButton::None;

        struct SizeData
        {
            bool init = true;
            int margin = 0;
            int border = 0;
            FontInfo fontInfo;
            FontMetrics fontMetrics;
            Size2I textSize;
        };
        SizeData size;

        std::shared_ptr<ListObserver<std::string> > textObserver;
        std::shared_ptr<Observer<TextEditPos> > cursorObserver;
        std::shared_ptr<Observer<TextEditSelection> > selectionObserver;
    };

    void TextEditWidget::_init(
        const std::shared_ptr<Context>& context,
        const std::shared_ptr<TextEditModel>& model,
        const std::shared_ptr<IWidget>& parent)
    {
        IMouseWidget::_init(context, "ftk::TextEditWidget", parent);
        FTK_P();

        setAcceptsKeyFocus(true);
        setBackgroundRole(ColorRole::Well);
        _setMouseHoverEnabled(true);
        setContextMenuCallback([this] { return _createContextMenu(); });

        p.model = model;
        
        p.fontSystem = context->getSystem<FontSystem>();

        p.textObserver = ListObserver<std::string>::create(
            p.model->observeText(),
            [this](const std::vector<std::string>& value)
            {
                FTK_P();
                if (p.callback)
                {
                    p.callback(value);
                }
                p.size.init = true;
                setSizeUpdate();
                setDrawUpdate();
            });

        p.cursorObserver = Observer<TextEditPos>::create(
            p.model->observeCursor(),
            [this](const TextEditPos&)
            {
                _cursorReset();
                setDrawUpdate();
            });

        p.selectionObserver = Observer<TextEditSelection>::create(
            p.model->observeSelection(),
            [this](const TextEditSelection& value)
            {
                _p->selection = value;
                setDrawUpdate();
            });
    }

    TextEditWidget::TextEditWidget() :
        _p(new Private)
    {}

    TextEditWidget::~TextEditWidget()
    {}

    std::shared_ptr<TextEditWidget> TextEditWidget::create(
        const std::shared_ptr<Context>& context,
        const std::shared_ptr<TextEditModel>& model,
        const std::shared_ptr<IWidget>& parent)
    {
        auto out = std::shared_ptr<TextEditWidget>(new TextEditWidget);
        out->_init(context, model, parent);
        return out;
    }

    void TextEditWidget::setCallback(const std::function<void(const std::vector<std::string>&)>& value)
    {
        _p->callback = value;
    }

    void TextEditWidget::setFocusCallback(const std::function<void(bool)>& value)
    {
        _p->focusCallback = value;
    }

    bool TextEditWidget::isReadOnly() const
    {
        return _p->model->isReadOnly();
    }

    void TextEditWidget::setReadOnly(bool value)
    {
        _p->model->setReadOnly(value);
    }

    void TextEditWidget::setOptions(const TextEditOptions& value)
    {
        FTK_P();
        if (value == p.options)
            return;
        p.options = value;
        p.size.init = true;
        setSizeUpdate();
        setDrawUpdate();
    }

    Box2I TextEditWidget::getCursorBox(bool margin) const
    {
        FTK_P();
        Box2I out;

        const auto& text = p.model->getText();
        const TextEditPos& cursor = p.model->getCursor();
        V2I pos(p.size.margin, p.size.margin);
        if (cursor.line >= 0 && cursor.line < static_cast<int>(text.size()))
        {
            pos.y += p.size.fontMetrics.lineHeight * cursor.line;
            const std::string& line = text[cursor.line];
            pos.x += p.fontSystem->getSize(line.substr(0, cursor.chr), p.size.fontInfo).w;
        }

        out = Box2I(pos.x, pos.y, p.size.border, p.size.fontMetrics.lineHeight);
        if (margin)
        {
            out = ftk::margin(out, p.size.margin);
        }
        return out;
    }

    void TextEditWidget::setGeometry(const Box2I& value)
    {
        IMouseWidget::setGeometry(value);
        FTK_P();
        if (auto parent = getParentT<ScrollArea>())
        {
            const Size2I size = parent->getGeometry().size();
            p.model->setPageRows(size.h / p.size.fontMetrics.lineHeight);
        }
    }

    void TextEditWidget::setVisible(bool value)
    {
        FTK_P();
        const bool changed = value != isVisible(false);
        IMouseWidget::setVisible(value);
        if (changed && !isVisible(false))
        {
            if (p.cursorVisible)
            {
                p.cursorVisible = false;
                setDrawUpdate();
            }
        }
    }

    void TextEditWidget::setEnabled(bool value)
    {
        FTK_P();
        const bool changed = value != isEnabled(false);
        IMouseWidget::setEnabled(value);
        if (changed && !isEnabled(false))
        {
            if (p.cursorVisible)
            {
                p.cursorVisible = false;
                setDrawUpdate();
            }
        }
    }

    void TextEditWidget::styleEvent(const StyleEvent& event)
    {
        IMouseWidget::styleEvent(event);
        FTK_P();
        if (event.hasChanges())
        {
            p.size.init = true;
        }
    }

    void TextEditWidget::tickEvent(
        bool parentsVisible,
        bool parentsEnabled,
        const TickEvent& event)
    {
        IMouseWidget::tickEvent(parentsVisible, parentsEnabled, event);
        FTK_P();

        if (hasKeyFocus())
        {
            const auto now = std::chrono::steady_clock::now();
            const std::chrono::duration<float> diff = now - p.cursorTimer;
            if (diff.count() > p.options.cursorBlink)
            {
                p.cursorVisible = !p.cursorVisible;
                setDrawUpdate();
                p.cursorTimer = now;
            }
        }
        else if (p.cursorVisible)
        {
            p.cursorVisible = false;
            setDrawUpdate();
        }

        if (p.autoScroll.x != 0 || p.autoScroll.y != 0)
        {
            const auto now = std::chrono::steady_clock::now();
            const std::chrono::duration<float> diff = now - p.autoScrollTimer;
            if (diff.count() > p.options.autoScrollTimeout)
            {
                auto cursor = p.model->getCursor();
                cursor.line += p.autoScroll.y;
                cursor.chr += p.autoScroll.x;
                p.model->setCursor(cursor);
                p.model->setSelection(TextEditSelection(p.cursorStart, cursor));
                p.autoScrollTimer = now;
            }
        }
    }
    
    Size2I TextEditWidget::getSizeHint() const
    {
        FTK_P();
        return margin(p.size.textSize, p.size.margin);
    }

    void TextEditWidget::sizeHintEvent(const SizeHintEvent& event)
    {
        IMouseWidget::sizeHintEvent(event);
        FTK_P();
        if (p.size.init)
        {
            p.size.init = false;
            p.size.margin = event.style->getSizeRole(SizeRole::MarginInside, event.displayScale);
            p.size.border = event.style->getSizeRole(SizeRole::Border, event.displayScale);
            p.size.fontInfo = p.options.fontInfo;
            p.size.fontInfo.size *= event.displayScale;
            p.size.fontMetrics = event.fontSystem->getMetrics(p.size.fontInfo);
            p.size.textSize = Size2I();
            const auto& text = p.model->getText();
            for (size_t i = 0; i < text.size(); ++i)
            {
                p.size.textSize.w = std::max(
                    event.fontSystem->getSize(text[i], p.size.fontInfo).w,
                    p.size.textSize.w);
                p.size.textSize.h += p.size.fontMetrics.lineHeight;
            }
        }
    }

    void TextEditWidget::drawEvent(
        const Box2I& drawRect,
        const DrawEvent& event)
    {
        IMouseWidget::drawEvent(drawRect, event);
        FTK_P();

        const Box2I& g = getGeometry();

        // Draw the selection.
        const auto& text = p.model->getText();
        const Box2I g2(
            g.min.x + p.size.margin,
            g.min.y + p.size.margin,
            g.w() - p.size.margin * 2,
            g.h() - p.size.margin * 2);
        if (p.selection.isValid() &&
            p.selection.first.line >= 0 &&
            p.selection.first.line < static_cast<int>(text.size()) &&
            p.selection.second.line >= 0 &&
            p.selection.second.line < static_cast<int>(text.size()))
        {
            std::vector<Box2I> boxes;
            const TextEditPos min = p.selection.min();
            const TextEditPos max = p.selection.max();
            if (min.line == max.line)
            {
                const std::string& line = text[min.line];
                const int w0 = event.fontSystem->getSize(line.substr(0, min.chr), p.size.fontInfo).w;
                const int w1 = event.fontSystem->getSize(line.substr(0, max.chr), p.size.fontInfo).w;
                boxes.push_back(Box2I(
                    g2.min.x + w0,
                    g2.min.y + min.line * p.size.fontMetrics.lineHeight,
                    std::max(w1 - w0, p.size.border * 2),
                    p.size.fontMetrics.lineHeight));
            }
            else
            {
                int w0 = event.fontSystem->getSize(text[min.line].substr(0, min.chr), p.size.fontInfo).w;
                int w1 = event.fontSystem->getSize(text[min.line], p.size.fontInfo).w;
                boxes.push_back(Box2I(
                    g2.min.x + w0,
                    g2.min.y + min.line * p.size.fontMetrics.lineHeight,
                    std::max(w1 - w0, p.size.border * 2),
                    p.size.fontMetrics.lineHeight));
                for (int i = min.line + 1; i < max.line; ++i)
                {
                    w0 = event.fontSystem->getSize(text[i], p.size.fontInfo).w;
                    boxes.push_back(Box2I(
                        g2.min.x,
                        g2.min.y + i * p.size.fontMetrics.lineHeight,
                        std::max(w0, p.size.border * 2),
                        p.size.fontMetrics.lineHeight));
                }
                w0 = event.fontSystem->getSize(text[max.line].substr(0, max.chr), p.size.fontInfo).w;
                boxes.push_back(Box2I(
                    g2.min.x,
                    g2.min.y + max.line * p.size.fontMetrics.lineHeight,
                    std::max(w0, p.size.border * 2),
                    p.size.fontMetrics.lineHeight));
            }
            for (const auto& box : boxes)
            {
                if (intersects(box, drawRect))
                {
                    event.render->drawRect(box, event.style->getColorRole(ColorRole::Checked, isEnabled()));
                }
            }
        }

        // Draw the text.
        V2I pos(g2.min);
        const bool enabled = isEnabled();
        const Color4F textColor = event.style->getColorRole(ColorRole::Text, enabled);
        for (const auto& line : text)
        {
            const Box2I g3(pos.x, pos.y, p.size.textSize.w, p.size.fontMetrics.lineHeight);
            if (intersects(g3, drawRect))
            {
                event.render->drawText(
                    event.fontSystem->getGlyphs(line, p.size.fontInfo),
                    p.size.fontMetrics,
                    pos,
                    textColor);
            }
            pos.y += p.size.fontMetrics.lineHeight;
        }

        // Draw the cursor.
        if (p.cursorVisible)
        {
            const Box2I cursor = getCursorBox();
            event.render->drawRect(
                Box2I(
                    g.min.x + cursor.min.x,
                    g.min.y + cursor.min.y,
                    cursor.w(),
                    cursor.h()),
                event.style->getColorRole(ColorRole::Text));
        }
    }

    void TextEditWidget::mouseMoveEvent(MouseMoveEvent& event)
    {
        IMouseWidget::mouseMoveEvent(event);
        FTK_P();
        // A double or a triple click has made its selection, which a move
        // before the release would take back to a drag from the press.
        if (MouseButton::Left == p.mousePress && !p.multiClick)
        {
            event.accept = true;
            V2I autoScroll;
            if (auto parent = getParentT<ScrollArea>())
            {
                const Box2I& g = parent->getGeometry();
                if (event.pos.x > g.max.x)
                {
                    autoScroll.x = 1;
                }
                else if (event.pos.x < g.min.x)
                {
                    autoScroll.x = -1;
                }
                if (event.pos.y > g.max.y)
                {
                    autoScroll.y = 1;
                }
                else if (event.pos.y < g.min.y)
                {
                    autoScroll.y = -1;
                }
            }
            if (autoScroll.x != 0 || autoScroll.y != 0)
            {
                if (autoScroll != p.autoScroll)
                {
                    p.autoScrollTimer = std::chrono::steady_clock::now();
                }
            }
            p.autoScroll = autoScroll;

            const TextEditPos cursor = _getCursorPos(event.pos);
            p.model->setCursor(cursor);
            p.model->setSelection(TextEditSelection(p.cursorStart, cursor));
        }
    }

    void TextEditWidget::mousePressEvent(MouseClickEvent& event)
    {
        IMouseWidget::mousePressEvent(event);
        FTK_P();
        if (MouseButton::Left == event.button)
        {
            event.accept = true;
            p.mousePress = event.button;
            p.cursorStart = _getCursorPos(event.pos);
            // A click puts the cursor there, a double click selects the
            // word, and a triple click the line.
            p.multiClick = event.clicks > 1;
            if (2 == event.clicks)
            {
                p.model->selectWord(p.cursorStart);
            }
            else if (event.clicks > 2)
            {
                p.model->selectLine(p.cursorStart.line);
            }
            else
            {
                p.model->setCursor(p.cursorStart);
            }
            takeKeyFocus();
        }
    }

    void TextEditWidget::mouseReleaseEvent(MouseClickEvent& event)
    {
        IMouseWidget::mouseReleaseEvent(event);
        FTK_P();
        event.accept = true;
        p.autoScroll = V2I();
        p.mousePress = MouseButton::None;
    }

    void TextEditWidget::keyFocusEvent(bool value)
    {
        IMouseWidget::keyFocusEvent(value);
        FTK_P();
        if (auto window = getWindow())
        {
            window->setTextInput(value);
        }
        if (p.focusCallback)
        {
            p.focusCallback(value);
        }
    }

    void TextEditWidget::keyPressEvent(KeyEvent& event)
    {
        FTK_P();
        if (hasKeyFocus())
        {
            switch (event.key)
            {
            case Key::Escape:
                event.accept = true;
                if (auto window = getWindow())
                {
                    window->setKeyFocus(window->getNextKeyFocus(shared_from_this()));
                }
                break;
            default:
                event.accept = p.model->key(event.key, event.modifiers);
                break;
            }
        }
        if (!event.accept)
        {
            IMouseWidget::keyPressEvent(event);
        }
    }

    void TextEditWidget::keyReleaseEvent(KeyEvent& event)
    {
        IMouseWidget::keyReleaseEvent(event);
        event.accept = true;
    }

    void TextEditWidget::textEvent(TextEvent& event)
    {
        event.accept = true;
        _p->model->input(event.text);
    }

    std::shared_ptr<Menu> TextEditWidget::_createContextMenu()
    {
        FTK_P();
        auto context = getContext();
        if (!context)
            return nullptr;

        // The window opens the menu instead of delivering the press, so
        // place the cursor here. An existing selection is left alone so
        // that right clicking inside it can still act on it.
        const TextEditSelection selection = p.model->getSelection();
        const TextEditPos cursor = _getCursorPos(_getMousePos());
        if (!selection.isValid() ||
            cursor < selection.min() ||
            cursor > selection.max())
        {
            p.model->setCursor(cursor);
        }
        takeKeyFocus();

        // Hold the model rather than the widget so the actions stay valid
        // if the text edit is destroyed while the menu is open.
        auto model = p.model;
        const bool readOnly = model->isReadOnly();
        const bool hasSelection = model->getSelection().isValid();
        const bool hasClipboard =
            !context->getSystem<ClipboardSystem>()->getText().empty();
        const auto& text = model->getText();
        const bool hasText =
            text.size() > 1 || (1 == text.size() && !text.front().empty());

        auto out = Menu::create(context);

        auto undo = Action::create(
            "Undo",
            "Undo",
            KeyShortcut(Key::Z, commandKeyModifier),
            [model] { model->undo(); });
        out->addAction(undo);
        out->setEnabled(undo, !readOnly && model->observeHasUndo()->get());

        auto redo = Action::create(
            "Redo",
            "Redo",
            KeyShortcut(Key::Y, commandKeyModifier),
            [model] { model->redo(); });
        out->addAction(redo);
        out->setEnabled(redo, !readOnly && model->observeHasRedo()->get());

        out->addDivider();

        auto cut = Action::create(
            "Cut",
            "Cut",
            KeyShortcut(Key::X, commandKeyModifier),
            [model] { model->cut(); });
        out->addAction(cut);
        out->setEnabled(cut, !readOnly && hasSelection);

        auto copy = Action::create(
            "Copy",
            "Copy",
            KeyShortcut(Key::C, commandKeyModifier),
            [model] { model->copy(); });
        out->addAction(copy);
        out->setEnabled(copy, hasSelection);

        auto paste = Action::create(
            "Paste",
            "Paste",
            KeyShortcut(Key::V, commandKeyModifier),
            [model] { model->paste(); });
        out->addAction(paste);
        out->setEnabled(paste, !readOnly && hasClipboard);

        out->addDivider();

        auto selectAll = Action::create(
            "Select All",
            KeyShortcut(Key::A, commandKeyModifier),
            [model] { model->selectAll(); });
        out->addAction(selectAll);
        out->setEnabled(selectAll, hasText);

        return out;
    }

    TextEditPos TextEditWidget::_getCursorPos(const V2I& value) const
    {
        FTK_P();
        TextEditPos out(0, 0);
        const Box2I& g = getGeometry();
        const auto& text = p.model->getText();
        out.line = clamp(
            (value.y - g.min.y - p.size.margin) / p.size.fontMetrics.lineHeight,
            0,
            static_cast<int>(text.size()) - 1);
        if (out.line >= 0 && out.line < static_cast<int>(text.size()))
        {
            const auto boxes = p.fontSystem->getBoxes(text[out.line], p.size.fontInfo);
            int end = value.x - g.min.x - p.size.margin;
            for (;
                out.chr < static_cast<int>(boxes.size()) && boxes[out.chr].max.x < end;
                ++out.chr)
                ;
        }
        return out;
    }

    void TextEditWidget::_cursorReset()
    {
        FTK_P();
        p.cursorVisible = true;
        p.cursorTimer = std::chrono::steady_clock::now();
    }
}
