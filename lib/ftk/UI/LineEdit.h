// SPDX-License-Identifier: BSD-3-Clause
// Copyright Contributors to the feather-tk project.

#pragma once

#include <ftk/UI/Export.h>
#include <ftk/UI/IMouseWidget.h>
#include <ftk/UI/IWindow.h>

namespace ftk
{
    class LineEditModel;
    class Menu;

    //! \name Text Widgets
    ///@{
        
    //! Text line edit.
    //! 
    //! \todo Double click to select text.
    class FTK_UI_API_TYPE LineEdit : public IMouseWidget
    {
    protected:
        void _init(
            const std::shared_ptr<Context>&,
            const std::shared_ptr<LineEditModel>&,
            const std::shared_ptr<IWidget>& parent);

        LineEdit();

    public:
        FTK_UI_API virtual ~LineEdit();

        //! Create a new widget
        FTK_UI_API static std::shared_ptr<LineEdit> create(
            const std::shared_ptr<Context>&,
            const std::shared_ptr<IWidget>& parent = nullptr);

        //! Create a new widget
        FTK_UI_API static std::shared_ptr<LineEdit> create(
            const std::shared_ptr<Context>&,
            const std::shared_ptr<LineEditModel>&,
            const std::shared_ptr<IWidget>& parent = nullptr);

        //! Get the model.
        FTK_UI_API const std::shared_ptr<LineEditModel>& getModel() const;

        //! \name Text
        ///@{

        //! Get the text.
        FTK_UI_API const std::string& getText() const;
        //! Set the text. The cursor moves to the start and the selection is
        //! cleared. The text changed callback is called; the callback is not.
        FTK_UI_API void setText(const std::string&);
        //! Clear the text.
        FTK_UI_API void clearText();

        //! Set the callback. The callback is triggered when the enter
        //! key is clicked and optionally when key focus is lost.
        FTK_UI_API void setCallback(const std::function<void(const std::string&)>&);

        //! Get whether the callback is triggered when focus is lost.
        FTK_UI_API bool hasCallbackOnFocusLost() const;

        //! Set whether the callback is triggered when focus is lost.
        FTK_UI_API void setCallbackOnFocusLost(bool);

        //! Set the text changed callback. This callback is triggered
        //! whenever the text is changed.
        FTK_UI_API void setTextChangedCallback(const std::function<void(const std::string&)>&);

        //! Get the formatting text.
        FTK_UI_API const std::string& getFormat() const;

        //! Set the formatting text, which is what the widget asks for the
        //! width of. Without one it asks for twenty characters, or for
        //! twelve when it is expanding and is given what room there is.
        FTK_UI_API void setFormat(const std::string&);

        //! Get the placeholder text.
        FTK_UI_API const std::string& getPlaceholder() const;

        //! Set the placeholder text: what the edit is for, shown dimmed
        //! while it is empty, for a field with no label beside it.
        FTK_UI_API void setPlaceholder(const std::string&);

        //! Set the focus callback.
        FTK_UI_API void setFocusCallback(const std::function<void(bool)>&);

        //! Set a callback for the escape key, called in place of letting
        //! go of the key focus: for a field whose owner has something
        //! better to do with it, such as closing.
        FTK_UI_API void setEscapeCallback(const std::function<void(void)>&);

        //! Get whether the text is read only. Read only text can still be
        //! selected and copied.
        FTK_UI_API bool isReadOnly() const;
        //! Set whether the text is read only.
        FTK_UI_API void setReadOnly(bool);

        //! Get what the text is: a touch screen's keyboard takes its
        //! layout from it.
        FTK_UI_API TextInputType getTextInputType() const;
        FTK_UI_API void setTextInputType(TextInputType);

        ///@}

        //! \name Selection
        ///@{

        //! Select all of the text.
        FTK_UI_API void selectAll();
        //! Clear the selection.
        FTK_UI_API void clearSelection();

        //! Get whether all of the text is selected when key focus is
        //! gained.
        FTK_UI_API bool hasSelectAllOnFocus() const;

        //! Set whether all of the text is selected when key focus is
        //! gained. Numeric edits use this so that typing replaces the
        //! value; a click can still place the cursor once the widget
        //! has focus.
        FTK_UI_API void setSelectAllOnFocus(bool);

        ///@}

        //! \name Font
        ///@{

        //! Get the font.
        FTK_UI_API FontType getFont() const;
        //! Set the font.
        FTK_UI_API void setFont(FontType);

        ///@}

        //! \name Border
        ///@{

        //! Get the border color role. The key focus color is drawn in its place
        //! while the edit has the key focus.
        FTK_UI_API ColorRole getBorderRole() const;
        //! Set the border color role.
        FTK_UI_API void setBorderRole(ColorRole);

        ///@}

        //! \name Well
        ///@{

        FTK_UI_API ColorRole getWellRole() const;
        FTK_UI_API void setWellRole(ColorRole);

        //! Get the room kept clear at the right of the text.
        FTK_UI_API int getRightInset() const;

        //! Set the room, in pixels, kept clear at the right of the text,
        //! for a widget placed over that end of the field.
        FTK_UI_API void setRightInset(int);

        ///@}

        FTK_UI_API Size2I getSizeHint() const override;
        FTK_UI_API void setGeometry(const Box2I&) override;
        FTK_UI_API void setVisible(bool) override;
        FTK_UI_API void setEnabled(bool) override;
        FTK_UI_API void tickEvent(
            bool,
            bool,
            const TickEvent&) override;
        FTK_UI_API void clipEvent(const Box2I&, bool) override;
        FTK_UI_API void styleEvent(const StyleEvent&) override;
        FTK_UI_API void sizeHintEvent(const SizeHintEvent&) override;
        FTK_UI_API void drawEvent(const Box2I&, const DrawEvent&) override;
        FTK_UI_API void mouseMoveEvent(MouseMoveEvent&) override;
        FTK_UI_API void mousePressEvent(MouseClickEvent&) override;
        //! Get the in-progress input method composition. Empty except
        //! while text is being composed.
        FTK_UI_API const std::string& getPreedit() const;

        FTK_UI_API void keyFocusEvent(bool) override;
        FTK_UI_API void keyPressEvent(KeyEvent&) override;
        FTK_UI_API void keyReleaseEvent(KeyEvent&) override;
        FTK_UI_API void textEvent(TextEvent&) override;
        FTK_UI_API void textEditingEvent(TextEditingEvent&) override;

    private:
        void _textInputStart();
        void _textInputAreaUpdate();
        std::shared_ptr<Menu> _createContextMenu();

        Box2I _getAlignGeometry() const;
        Box2I _getMarginGeometry() const;
        Box2I _getTextGeometry() const;

        int _toCursor(int) const;
        int _toPos(int) const;

        void _scrollUpdate(int);

        FTK_PRIVATE();
    };
        
    ///@}
}
