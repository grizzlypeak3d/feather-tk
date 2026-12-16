// SPDX-License-Identifier: BSD-3-Clause
// Copyright Contributors to the feather-tk project.

#include <ftk/UI/ComboBoxPrivate.h>

#include <ftk/Core/String.h>

#include <ftk/UI/DrawUtil.h>

#include <optional>

namespace ftk
{
    ComboBoxItem::ComboBoxItem(
        const std::string& text,
        const std::string& icon) :
        text(text),
        icon(icon)
    {}

    struct ComboBox::Private
    {
        std::vector<ComboBoxItem> items;
        int currentIndex = -1;
        std::function<void(int)> indexCallback;
        std::function<void(const ComboBoxItem&)> itemCallback;
        FontType font = FontType::Regular;
        std::string text;
        size_t elide = 0;
        ElideMode elideMode = ElideMode::Right;
        std::string icon;
        std::shared_ptr<Image> iconImage;
        std::shared_ptr<Image> arrowIconImage;
        float iconScale = 1.F;
        std::shared_ptr<ComboBoxMenu> menu;

        struct SizeData
        {
            bool init = true;
            int margin = 0;
            int keyFocus = 0;
            int pad = 0;
            int cornerRadius = 0;
            FontInfo fontInfo;
            FontMetrics fontMetrics;
            Size2I textSize;
            Size2I sizeHint;
            // How much narrower than that an expanding box can be.
            int expandingWidth = 0;
        };
        SizeData size;

        struct DrawData
        {
            Box2I bg;
            Box2I inside;
            TriMesh2F bgMesh;
            TriMesh2F keyFocus;
            std::vector<std::shared_ptr<Glyph> > glyphs;
        };
        std::optional<DrawData> draw;
    };

    void ComboBox::_init(
        const std::shared_ptr<Context>& context,
        const std::shared_ptr<IWidget>& parent)
    {
        IMouseWidget::_init(context, "ftk::ComboBox", parent);
        setAcceptsKeyFocus(true);
        // The arrows change the item, so the box says it has them.
        setKeyFocusAlwaysVisible(true);
        _setMouseHoverEnabled(true);
        _setMousePressEnabled(true);
    }

    ComboBox::ComboBox() :
        _p(new Private)
    {}

    ComboBox::~ComboBox()
    {}

    std::shared_ptr<ComboBox> ComboBox::create(
        const std::shared_ptr<Context>& context,
        const std::shared_ptr<IWidget>& parent)
    {
        auto out = std::shared_ptr<ComboBox>(new ComboBox);
        out->_init(context, parent);
        return out;
    }

    std::shared_ptr<ComboBox> ComboBox::create(
        const std::shared_ptr<Context>& context,
        const std::vector<ComboBoxItem>& items,
        const std::shared_ptr<IWidget>& parent)
    {
        auto out = create(context, parent);
        out->setItems(items);
        return out;
    }

    std::shared_ptr<ComboBox> ComboBox::create(
        const std::shared_ptr<Context>& context,
        const std::vector<std::string>& items,
        const std::shared_ptr<IWidget>& parent)
    {
        auto out = create(context, parent);
        out->setItems(items);
        return out;
    }

    const std::vector<ComboBoxItem>& ComboBox::getItems() const
    {
        return _p->items;
    }

    void ComboBox::setItems(const std::vector<ComboBoxItem>& value)
    {
        FTK_P();
        if (value == p.items)
            return;
        p.items = value;
        p.currentIndex = !p.items.empty() ?
            clamp(p.currentIndex, 0, static_cast<int>(p.items.size()) - 1) :
            -1;
        const ComboBoxItem item = _getItem(p.currentIndex);
        p.text = item.text;
        p.icon = item.icon;
        p.iconImage.reset();
        p.size.init = true;
        setSizeUpdate();
        setDrawUpdate();
    }

    void ComboBox::setItems(const std::vector<std::string>& value)
    {
        FTK_P();
        std::vector<ComboBoxItem> items;
        for (const auto& s : value)
        {
            items.push_back(ComboBoxItem(s));
        }
        setItems(items);
    }

    int ComboBox::getCurrentIndex() const
    {
        return _p->currentIndex;
    }

    void ComboBox::setCurrentIndex(int value)
    {
        FTK_P();
        const int tmp = !p.items.empty() ?
            clamp(value, 0, static_cast<int>(p.items.size()) - 1) :
            -1;
        if (tmp == p.currentIndex)
            return;
        p.currentIndex = tmp;
        const ComboBoxItem item = _getItem(p.currentIndex);
        p.text = item.text;
        p.icon = item.icon;
        p.iconImage.reset();
        p.size.init = true;
        setSizeUpdate();
        setDrawUpdate();
    }

    void ComboBox::setIndexCallback(const std::function<void(int)>& value)
    {
        _p->indexCallback = value;
    }

    void ComboBox::setItemCallback(const std::function<void(const ComboBoxItem&)>& value)
    {
        _p->itemCallback = value;
    }

    size_t ComboBox::getElide() const
    {
        return _p->elide;
    }

    ElideMode ComboBox::getElideMode() const
    {
        return _p->elideMode;
    }

    void ComboBox::setElide(size_t value, ElideMode mode)
    {
        FTK_P();
        if (value == p.elide && mode == p.elideMode)
            return;
        p.elide = value;
        p.elideMode = mode;
        p.size.init = true;
        setSizeUpdate();
        setDrawUpdate();
    }

    FontType ComboBox::getFont() const
    {
        return _p->font;
    }

    void ComboBox::setFont(FontType value)
    {
        FTK_P();
        if (value == p.font)
            return;
        p.font = value;
        p.size.init = true;
        setSizeUpdate();
        setDrawUpdate();
    }

    Size2I ComboBox::getSizeHint() const
    {
        FTK_P();
        Size2I out = p.size.sizeHint;
        if (Stretch::Expanding == getHStretch())
        {
            out.w -= p.size.expandingWidth;
        }
        return out;
    }

    void ComboBox::setGeometry(const Box2I& value)
    {
        if (value != getGeometry())
        {
            _p->draw.reset();
        }
        IMouseWidget::setGeometry(value);
    }

    void ComboBox::styleEvent(const StyleEvent& event)
    {
        IMouseWidget::styleEvent(event);
        FTK_P();
        if (event.hasChanges())
        {
            p.size.init = true;
            p.draw.reset();
        }
    }

    void ComboBox::sizeHintEvent(const SizeHintEvent& event)
    {
        IMouseWidget::sizeHintEvent(event);
        FTK_P();

        bool init = false;
        if (p.size.init)
        {
            init = true;
            p.size.init = false;
            p.size.margin = event.style->getSizeRole(SizeRole::MarginInside, event.displayScale);
            p.size.keyFocus = event.style->getSizeRole(SizeRole::KeyFocus, event.displayScale);
            p.size.pad = event.style->getSizeRole(SizeRole::LabelPad, event.displayScale);
            p.size.cornerRadius = event.style->getSizeRole(SizeRole::CornerRadius, event.displayScale);
            p.size.fontInfo = event.style->getFont(p.font, event.displayScale);
            p.size.fontMetrics = event.fontSystem->getMetrics(p.size.fontInfo);
            p.size.textSize = Size2I();
            int expandingWidth = 0;
            for (const auto& i : p.items)
            {
                if (!i.text.empty())
                {
                    const Size2I textSize = event.fontSystem->getSize(
                        p.elide > 0 ? elide(i.text, p.elide, p.elideMode) : i.text,
                        p.size.fontInfo);
                    p.size.textSize.w = std::max(p.size.textSize.w, textSize.w);
                    p.size.textSize.h = std::max(p.size.textSize.h, textSize.h);
                    if (0 == p.elide)
                    {
                        expandingWidth = std::max(
                            expandingWidth,
                            event.fontSystem->getSize(
                                elide(i.text, expandingElide, p.elideMode),
                                p.size.fontInfo).w);
                    }
                }
            }
            p.size.expandingWidth = 0 == p.elide ?
                std::max(0, p.size.textSize.w - expandingWidth) :
                0;
            p.draw.reset();
        }

        if (event.displayScale != p.iconScale)
        {
            init = true;
            p.iconScale = event.displayScale;
            p.iconImage.reset();
            p.arrowIconImage.reset();
        }
        if (!p.icon.empty() && !p.iconImage)
        {
            init = true;
            p.iconImage = event.iconSystem->get(p.icon, event.displayScale);
        }
        if (!p.arrowIconImage)
        {
            init = true;
            p.arrowIconImage = event.iconSystem->get("MenuArrow", event.displayScale);
        }

        if (init)
        {
            p.size.sizeHint.w = p.size.textSize.w + p.size.pad * 2;
            p.size.sizeHint.h = p.size.fontMetrics.lineHeight;
            if (p.iconImage)
            {
                p.size.sizeHint.w += p.iconImage->getWidth();
                p.size.sizeHint.h = std::max(p.size.sizeHint.h, p.iconImage->getHeight());
            }
            if (p.arrowIconImage)
            {
                p.size.sizeHint.w += p.arrowIconImage->getWidth();
                p.size.sizeHint.h = std::max(p.size.sizeHint.h, p.arrowIconImage->getHeight());
            }
            p.size.sizeHint = margin(p.size.sizeHint, p.size.margin + p.size.keyFocus);
        }
    }

    void ComboBox::clipEvent(const Box2I& clipRect, bool clipped)
    {
        IMouseWidget::clipEvent(clipRect, clipped);
        FTK_P();
        if (clipped)
        {
            p.draw.reset();
        }
    }

    void ComboBox::drawEvent(
        const Box2I& drawRect,
        const DrawEvent& event)
    {
        IMouseWidget::drawEvent(drawRect, event);
        FTK_P();

        if (!p.draw.has_value())
        {
            p.draw = Private::DrawData();
            p.draw->bg = getGeometry();
            p.draw->inside = margin(p.draw->bg, -(p.size.margin + p.size.keyFocus));
            p.draw->bgMesh = rect(p.draw->bg, p.size.cornerRadius);
            p.draw->keyFocus = border(p.draw->bg, p.size.keyFocus, p.size.cornerRadius);
        }

        // Draw the background.
        event.render->drawMesh(
            p.draw->bgMesh,
            event.style->getColorRole(ColorRole::Button));

        // Draw the mouse state.
        if (_isMousePressed())
        {
            event.render->drawMesh(
                p.draw->bgMesh,
                event.style->getColorRole(ColorRole::Pressed));
        }
        else if (_isMouseInside())
        {
            event.render->drawMesh(
                p.draw->bgMesh,
                event.style->getColorRole(ColorRole::Hover));
        }

        // Draw the focus. No border: the fill sets the button apart, as
        // it does the tool bar groups.
        if (showKeyFocus())
        {
            event.render->drawMesh(
                p.draw->keyFocus,
                event.style->getColorRole(ColorRole::KeyFocus));
        }

        // Draw the icon.
        int x = p.draw->inside.x();
        if (p.iconImage)
        {
            const Size2I& iconSize = p.iconImage->getSize();
            event.render->drawImage(
                p.iconImage,
                Box2I(
                    x,
                    p.draw->inside.y() + p.draw->inside.h() / 2 - iconSize.h / 2,
                    iconSize.w,
                    iconSize.h),
                event.style->getColorRole(ColorRole::Text, isEnabled()));
            x += iconSize.w;
        }

        // Draw the text.
        if (!p.text.empty())
        {
            if (p.draw->glyphs.empty())
            {
                const int width =
                    p.draw->inside.x() + p.draw->inside.w() -
                    (p.arrowIconImage ? p.arrowIconImage->getWidth() : 0) -
                    p.size.pad * 2 - x;
                p.draw->glyphs = event.fontSystem->getGlyphs(
                    elideToWidth(event.fontSystem, p.text, p.size.fontInfo, width, p.elideMode),
                    p.size.fontInfo);
            }
            event.render->drawText(
                p.draw->glyphs,
                p.size.fontMetrics,
                V2I(x + p.size.pad,
                    p.draw->inside.y() + p.draw->inside.h() / 2 - p.size.textSize.h / 2),
                event.style->getColorRole(ColorRole::Text, isEnabled()));
        }

        // Draw the arrow icon.
        if (p.arrowIconImage)
        {
            const Size2I& iconSize = p.arrowIconImage->getSize();
            event.render->drawImage(
                p.arrowIconImage,
                Box2I(
                    p.draw->inside.x() + p.draw->inside.w() - iconSize.w,
                    p.draw->inside.y() + p.draw->inside.h() / 2 - iconSize.h / 2,
                    iconSize.w,
                    iconSize.h),
                event.style->getColorRole(ColorRole::Arrow, isEnabled()));
        }
    }

    void ComboBox::mouseEnterEvent(MouseEnterEvent& event)
    {
        IMouseWidget::mouseEnterEvent(event);
        event.accept = true;
        setDrawUpdate();
    }

    void ComboBox::mouseLeaveEvent()
    {
        IMouseWidget::mouseLeaveEvent();
        setDrawUpdate();
    }

    void ComboBox::mousePressEvent(MouseClickEvent& event)
    {
        IMouseWidget::mousePressEvent(event);
        FTK_P();
        _click();
        setDrawUpdate();
    }

    void ComboBox::mouseReleaseEvent(MouseClickEvent& event)
    {
        IMouseWidget::mouseReleaseEvent(event);
        setDrawUpdate();
    }

    void ComboBox::keyPressEvent(KeyEvent& event)
    {
        FTK_P();
        if (0 == event.modifiers)
        {
            switch (event.key)
            {
            case Key::Up:
                event.accept = true;
                _commit(p.currentIndex - 1);
                break;
            case Key::Down:
                event.accept = true;
                _commit(p.currentIndex + 1);
                break;
            case Key::Home:
                event.accept = true;
                _commit(0);
                break;
            case Key::End:
                event.accept = true;
                _commit(static_cast<int>(p.items.size()) - 1);
                break;
            case Key::Return:
                event.accept = true;
                _click();
                break;
            case Key::Escape:
                if (hasKeyFocus() && showKeyFocus())
                {
                    event.accept = true;
                    releaseKeyFocus();
                }
                break;
            default: break;
            }
        }
        if (!event.accept)
        {
            IMouseWidget::keyPressEvent(event);
        }
    }

    void ComboBox::keyReleaseEvent(KeyEvent& event)
    {
        IMouseWidget::keyReleaseEvent(event);
        event.accept = true;
    }

    ComboBoxItem ComboBox::_getItem(int value) const
    {
        FTK_P();
        ComboBoxItem out;
        if (value >= 0 && value < static_cast<int>(p.items.size()))
        {
            out = p.items[value];
        }
        return out;
    }

    void ComboBox::_click()
    {
        FTK_P();
        takeKeyFocus();
        if (auto context = getContext())
        {
            if (!p.menu && !p.items.empty())
            {
                p.menu = ComboBoxMenu::create(context, p.items, p.currentIndex);
                p.menu->open(getWindow(), getGeometry());
                auto weak = std::weak_ptr<ComboBox>(std::dynamic_pointer_cast<ComboBox>(shared_from_this()));
                p.menu->setCallback(
                    [weak](int index)
                    {
                        if (auto widget = weak.lock())
                        {
                            widget->_p->menu->close();
                            if (index != -1)
                            {
                                widget->_commit(index);
                            }
                        }
                    });
                p.menu->setCloseCallback(
                    [weak]
                    {
                        if (auto widget = weak.lock())
                        {
                            widget->_p->menu.reset();
                        }
                    });
            }
            else if (p.menu)
            {
                p.menu->close();
                p.menu.reset();
            }
        }
    }

    void ComboBox::_commit(int value)
    {
        FTK_P();
        const int currentIndex = p.currentIndex;
        setCurrentIndex(value);
        if (p.currentIndex != currentIndex)
        {
            if (p.indexCallback)
            {
                p.indexCallback(p.currentIndex);
            }
            if (p.itemCallback)
            {
                p.itemCallback(_getItem(p.currentIndex));
            }
        }
    }
}
