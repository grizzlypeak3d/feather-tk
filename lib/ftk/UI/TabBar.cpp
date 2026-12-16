// SPDX-License-Identifier: BSD-3-Clause
// Copyright Contributors to the feather-tk project.

#include <ftk/UI/TabBarPrivate.h>

#include <ftk/UI/ButtonGroup.h>
#include <ftk/UI/ComboBoxMenu.h>
#include <ftk/UI/RowLayout.h>
#include <ftk/UI/ScrollWidget.h>
#include <ftk/UI/ToolButton.h>

namespace ftk
{
    struct TabBar::Private
    {
        std::vector<std::string> text;
        std::vector<std::string> tooltips;
        int current = -1;
        bool closable = false;

        std::vector<std::shared_ptr<TabBarButton> > buttons;
        std::shared_ptr<ButtonGroup> buttonGroup;
        std::vector<std::shared_ptr<ToolButton> > closeButtons;
        std::shared_ptr<ButtonGroup> closeButtonGroup;
        std::shared_ptr<HorizontalLayout> buttonLayout;
        std::shared_ptr<ScrollWidget> scrollWidget;
        std::shared_ptr<ToolButton> menuButton;
        std::shared_ptr<ComboBoxMenu> menu;
        std::shared_ptr<HorizontalLayout> layout;

        std::function<void(int)> callback;
        std::function<void(int)> closeCallback;

        int currentFocus = -1;
        bool scrollToCurrent = false;
    };

    void TabBar::_init(
        const std::shared_ptr<Context>& context,
        const std::shared_ptr<IWidget>& parent)
    {
        IContainer::_init(context, "ftk::TabBar", parent);
        FTK_P();

        setAcceptsKeyFocus(true);

        p.buttonGroup = ButtonGroup::create(context, ButtonGroupType::Radio);

        p.closeButtonGroup = ButtonGroup::create(context, ButtonGroupType::Click);

        // A hairline between the tabs, like the one between bellows.
        p.buttonLayout = HorizontalLayout::create(context);
        p.buttonLayout->setSpacingRole(SizeRole::Border);

        p.scrollWidget = ScrollWidget::create(context, ScrollType::Horizontal);
        p.scrollWidget->setScrollBarsVisible(false);
        p.scrollWidget->setBorder(false);
        p.scrollWidget->setStretch(Stretch::Expanding, Stretch::Fixed);
        p.scrollWidget->setWidget(p.buttonLayout);

        p.menuButton = ToolButton::create(context);
        // The popup icon rather than a plain icon: this is a popup button,
        // and the arrow takes the arrow color.
        p.menuButton->setPopupIcon(true);

        p.layout = HorizontalLayout::create(context);
        _setWidget(p.layout);
        p.layout->setSpacingRole(SizeRole::None);
        p.scrollWidget->setParent(p.layout);
        // A tab that was just added has no geometry to scroll to until the
        // layout has been done, which is when the scroll size changes.
        p.scrollWidget->setScrollInfoCallback(
            [this](const ScrollInfo&)
            {
                if (_p->scrollToCurrent)
                {
                    _scrollToCurrent();
                    _p->scrollToCurrent = false;
                }
            });
        p.menuButton->setParent(p.layout);

        _widgetUpdate();

        p.buttonGroup->setClickedCallback(
            [this](int index)
            {
                FTK_P();
                takeKeyFocus();
                p.current = index;
                p.currentFocus = index;
                if (p.callback)
                {
                    p.callback(index);
                }
                _currentUpdate();
            });

        p.closeButtonGroup->setClickedCallback(
            [this](int index)
            {
                FTK_P();
                if (p.closeCallback)
                {
                    p.closeCallback(index);
                }
            });

        p.menuButton->setClickedCallback(
            [this]
            {
                FTK_P();
                if (auto context = getContext())
                {
                    if (!p.menu)
                    {
                        std::vector<ComboBoxItem> items;
                        for (const auto& text : p.text)
                        {
                            items.push_back(ComboBoxItem(text));
                        }
                        p.menu = ComboBoxMenu::create(context, items, p.current);
                        p.menu->open(getWindow(), p.menuButton->getGeometry());
                        auto weak = std::weak_ptr<TabBar>(std::dynamic_pointer_cast<TabBar>(shared_from_this()));
                        p.menu->setCallback(
                            [weak](int index)
                            {
                                if (auto widget = weak.lock())
                                {
                                    widget->_p->menu->close();
                                    if (index != -1)
                                    {
                                        widget->setCurrent(index);
                                        if (widget->_p->callback)
                                        {
                                            widget->_p->callback(index);
                                        }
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
                    else
                    {
                        p.menu->close();
                        p.menu.reset();
                    }
                }
            });
    }

    TabBar::TabBar() :
        _p(new Private)
    {}

    TabBar::~TabBar()
    {}

    std::shared_ptr<TabBar> TabBar::create(
        const std::shared_ptr<Context>& context,
        const std::shared_ptr<IWidget>& parent)
    {
        auto out = std::shared_ptr<TabBar>(new TabBar);
        out->_init(context, parent);
        return out;
    }

    const std::vector<std::string>& TabBar::getTabs() const
    {
        return _p->text;
    }

    void TabBar::setTabs(
        const std::vector<std::string>& value,
        const std::vector<std::string>& tooltips)
    {
        FTK_P();
        if (value == p.text && tooltips == p.tooltips)
            return;
        p.text = value;
        p.tooltips = tooltips;
        p.tooltips.resize(p.text.size());
        p.current = !p.text.empty() ?
            clamp(p.current, 0, static_cast<int>(p.text.size()) - 1) :
            -1;
        p.currentFocus = !p.text.empty() ?
            clamp(p.currentFocus, 0, static_cast<int>(p.text.size()) - 1) :
            -1;
        _widgetUpdate();
        _currentUpdate();
    }

    void TabBar::addTab(
        const std::string& value,
        const std::string& tooltip)
    {
        FTK_P();
        p.text.push_back(value);
        p.tooltips.push_back(tooltip);
        if (-1 == p.current)
        {
            p.current = 0;
        }
        if (-1 == p.currentFocus)
        {
            p.currentFocus = 0;
        }
        _widgetUpdate();
        _currentUpdate();
    }

    void TabBar::removeTab(int index)
    {
        FTK_P();
        if (index >= 0 && index < static_cast<int>(p.text.size()))
        {
            p.text.erase(p.text.begin() + index);
            p.tooltips.erase(p.tooltips.begin() + index);
            if (p.current >= static_cast<int>(p.text.size()))
            {
                p.current = p.current - 1;
            }
            if (p.currentFocus >= static_cast<int>(p.text.size()))
            {
                p.currentFocus = p.currentFocus - 1;
            }
            _widgetUpdate();
            _currentUpdate();
        }
    }

    void TabBar::clear()
    {
        FTK_P();
        p.text.clear();
        p.tooltips.clear();
        p.current = -1;
        p.currentFocus = -1;
        _widgetUpdate();
        _currentUpdate();
    }

    int TabBar::getCurrent() const
    {
        return _p->current;
    }

    void TabBar::setCurrent(int value)
    {
        FTK_P();
        const int tmp = !p.text.empty() ?
            clamp(value, 0, static_cast<int>(p.text.size()) - 1) :
            -1;
        if (tmp == p.current)
            return;
        p.current = tmp;
        p.buttonGroup->setChecked(p.current, true);
        p.currentFocus = tmp;
        _currentUpdate();
    }

    void TabBar::setCallback(const std::function<void(int)>& value)
    {
        _p->callback = value;
    }

    void TabBar::setText(int index, const std::string& text)
    {
        FTK_P();
        if (index >= 0 &&
            index < static_cast<int>(p.text.size()) &&
            index < static_cast<int>(p.buttons.size()))
        {
            p.text[index] = text;
            p.buttons[index]->setText(text);
        }
    }

    void TabBar::setTabTooltip(int index, const std::string& tooltip)
    {
        FTK_P();
        if (index >= 0 &&
            index < static_cast<int>(p.tooltips.size()) &&
            index < static_cast<int>(p.buttons.size()))
        {
            p.tooltips[index] = tooltip;
            p.buttons[index]->setTooltip(tooltip);
        }
    }

    bool TabBar::isMenuVisible() const
    {
        return _p->menuButton->isVisible(false);
    }

    void TabBar::setMenuVisible(bool value)
    {
        _p->menuButton->setVisible(value);
    }

    bool TabBar::isClosable() const
    {
        return _p->closable;
    }

    void TabBar::setClosable(bool value)
    {
        FTK_P();
        if (value == p.closable)
            return;
        p.closable = value;
        _widgetUpdate();
    }

    void TabBar::setCloseCallback(const std::function<void(int)>& value)
    {
        _p->closeCallback = value;
    }

    bool TabBar::isScrollBarVisible() const
    {
        return _p->scrollWidget->areScrollBarsVisible();
    }

    void TabBar::setScrollBarVisible(bool value)
    {
        _p->scrollWidget->setScrollBarsVisible(value);
    }

    void TabBar::keyFocusEvent(bool value)
    {
        IWidget::keyFocusEvent(value);
        _currentUpdate();
    }

    void TabBar::keyPressEvent(KeyEvent& event)
    {
        FTK_P();
        if (0 == event.modifiers)
        {
            switch (event.key)
            {
            case Key::Left:
                if (hasKeyFocus())
                {
                    event.accept = true;
                    _setCurrent(p.currentFocus - 1);
                }
                break;
            case Key::Right:
                if (hasKeyFocus())
                {
                    event.accept = true;
                    _setCurrent(p.currentFocus + 1);
                }
                break;
            case Key::Home:
                if (hasKeyFocus())
                {
                    event.accept = true;
                    _setCurrent(0);
                }
                break;
            case Key::End:
                if (hasKeyFocus())
                {
                    event.accept = true;
                    _setCurrent(static_cast<int>(p.text.size()) - 1);
                }
                break;
            case Key::Return:
                if (hasKeyFocus() && p.currentFocus >= 0 && p.currentFocus < static_cast<int>(p.buttons.size()))
                {
                    event.accept = true;
                    p.buttons[p.currentFocus]->click();
                }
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
            IWidget::keyPressEvent(event);
        }
    }

    void TabBar::keyReleaseEvent(KeyEvent& event)
    {
        IWidget::keyReleaseEvent(event);
        event.accept = true;
    }

    void TabBar::_widgetUpdate()
    {
        FTK_P();
        p.buttons.clear();
        p.buttonGroup->clearButtons();
        p.closeButtons.clear();
        p.closeButtonGroup->clearButtons();
        p.buttonLayout->clear();
        if (auto context = getContext())
        {
            for (size_t i = 0; i < p.text.size(); ++i)
            {
                // The tab and its close button touch; the tabs are spaced.
                auto tabLayout = HorizontalLayout::create(context, p.buttonLayout);
                tabLayout->setSpacingRole(SizeRole::None);
                auto button = TabBarButton::create(context, p.text[i], tabLayout);
                button->setTooltip(p.tooltips[i]);
                // A close button finishes the tab: it takes the top right
                // corner.
                button->setRoundedCorners({ true, !p.closable, false, false });
                p.buttons.push_back(button);
                p.buttonGroup->addButton(button);

                if (p.closable)
                {
                    auto closeButton = ToolButton::create(context, tabLayout);
                    closeButton->setAcceptsKeyFocus(false);
                    closeButton->setIcon("Close");
                    p.closeButtons.push_back(closeButton);
                    p.closeButtonGroup->addButton(closeButton);
                }
            }
        }
        p.buttonGroup->setChecked(p.current, true);
        p.menuButton->setEnabled(!p.text.empty());
    }

    void TabBar::_setCurrent(int value)
    {
        FTK_P();
        const int tmp = !p.text.empty() ?
            clamp(value, 0, static_cast<int>(p.text.size()) - 1) :
            -1;
        if (tmp == p.currentFocus)
            return;
        p.currentFocus = tmp;
        _currentUpdate();
    }

    void TabBar::_currentUpdate()
    {
        FTK_P();
        const bool focus = hasKeyFocus();
        for (size_t i = 0; i < p.buttons.size(); ++i)
        {
            p.buttons[i]->setCurrent(p.currentFocus == static_cast<int>(i) && focus);
        }
        for (size_t i = 0; i < p.closeButtons.size(); ++i)
        {
            // The same rule the tab's own button uses, because the two
            // underlines are read as one: the close button sits inside the
            // tab and its accent continues the tab's along the bottom edge.
            // Given only the current tab's colour it would go two-tone as
            // soon as the tab is focused.
            const bool current = p.current == static_cast<int>(i);
            const bool currentFocus = focus && p.currentFocus == static_cast<int>(i);
            p.closeButtons[i]->setSegment(
                current ? ColorRole::Button : ColorRole::None,
                { false, true, false, false });
            p.closeButtons[i]->setTextRole(current ? ColorRole::Text : ColorRole::TextDisabled);
            p.closeButtons[i]->setAccentUnderline(
                currentFocus ? ColorRole::KeyFocus :
                (current ? ColorRole::Checked : ColorRole::None));
        }
        // Now, for a tab that is already laid out, and again after the
        // layout for one that is not.
        _scrollToCurrent();
        p.scrollToCurrent = true;
    }

    void TabBar::_scrollToCurrent()
    {
        FTK_P();
        if (p.currentFocus >= 0 && p.currentFocus < static_cast<int>(p.buttons.size()))
        {
            // The whole tab, with its close button.
            Box2I g = p.buttons[p.currentFocus]->getGeometry();
            if (p.currentFocus < static_cast<int>(p.closeButtons.size()))
            {
                g = expand(g, p.closeButtons[p.currentFocus]->getGeometry());
            }
            p.scrollWidget->scrollTo(g - p.buttonLayout->getGeometry().min);
        }
    }
}
