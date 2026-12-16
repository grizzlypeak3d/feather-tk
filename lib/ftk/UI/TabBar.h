// SPDX-License-Identifier: BSD-3-Clause
// Copyright Contributors to the feather-tk project.

#pragma once

#include <ftk/UI/Export.h>
#include <ftk/UI/IContainer.h>
#include <ftk/UI/IWidget.h>

namespace ftk
{
    //! \name Layouts
    ///@{

    //! Tab bar widget.
    //! 
    //! \todo Add scrolling for the tab buttons.
    class FTK_UI_API_TYPE TabBar : public IContainer
    {
    protected:
        void _init(
            const std::shared_ptr<Context>&,
            const std::shared_ptr<IWidget>& parent);

        TabBar();

    public:
        FTK_UI_API virtual ~TabBar();

        //! Create a new widget.
        FTK_UI_API static std::shared_ptr<TabBar> create(
            const std::shared_ptr<Context>&,
            const std::shared_ptr<IWidget>& parent = nullptr);

        //! Get the tabs.
        FTK_UI_API const std::vector<std::string>& getTabs() const;

        //! Set the tabs.
        FTK_UI_API void setTabs(
            const std::vector<std::string>&,
            const std::vector<std::string>& tooltips = std::vector<std::string>());

        //! Add a tab.
        FTK_UI_API void addTab(
            const std::string&,
            const std::string& tooltip = std::string());

        //! Remove a tab.
        FTK_UI_API void removeTab(int);

        //! Clear the tabs.
        FTK_UI_API void clear();

        //! Get the current tab.
        FTK_UI_API int getCurrent() const;

        //! Set the current tab.
        FTK_UI_API void setCurrent(int);

        //! Set the current tab callback.
        FTK_UI_API void setCallback(const std::function<void(int)>&);

        //! Set the tab text.
        FTK_UI_API void setText(int index, const std::string&);

        //! Set the tab tooltip.
        FTK_UI_API void setTabTooltip(int index, const std::string&);

        //! Get whether the menu of the tabs is visible.
        FTK_UI_API bool isMenuVisible() const;

        //! Set whether the menu of the tabs is visible, for a tab bar
        //! beside a menu that has them.
        FTK_UI_API void setMenuVisible(bool);

        //! Get whether the tabs are closable.
        FTK_UI_API bool isClosable() const;

        //! Set whether the tabs are closable.
        FTK_UI_API void setClosable(bool);

        //! Set the tab close callback.
        FTK_UI_API void setCloseCallback(const std::function<void(int)>&);

        //! Get whether the scroll bar is visible.
        FTK_UI_API bool isScrollBarVisible() const;

        //! Set whether the scroll bar is visible.
        FTK_UI_API void setScrollBarVisible(bool);

        FTK_UI_API void keyFocusEvent(bool) override;
        FTK_UI_API void keyPressEvent(KeyEvent&) override;
        FTK_UI_API void keyReleaseEvent(KeyEvent&) override;

    private:
        void _widgetUpdate();
        void _setCurrent(int);
        void _currentUpdate();
        void _scrollToCurrent();

        FTK_PRIVATE();
    };

    ///@}
}
