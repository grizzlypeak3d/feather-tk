// SPDX-License-Identifier: BSD-3-Clause
// Copyright Contributors to the feather-tk project.

#include <ftk/UI/FloatEdit.h>

#include <ftk/UI/IncButtons.h>
#include <ftk/UI/LineEdit.h>
#include <ftk/UI/LineEditModel.h>
#include <ftk/UI/RowLayout.h>
#include <ftk/UI/ToolButton.h>

#include <ftk/Core/Format.h>

#include <algorithm>
#include <cmath>

namespace ftk
{
    struct FloatEdit::Private
    {
        std::shared_ptr<FloatModel> model;
        int precision = 2;
        //! The room the field is given: for a number of the ordinary
        //! kind, or what setFormat() was given.
        std::string format = "00000.00";

        std::shared_ptr<LineEdit> lineEdit;
        std::shared_ptr<IncButtons> incButtons;
        std::shared_ptr<HorizontalLayout> layout;
        std::function<void(float)> callback;

        std::shared_ptr<Observer<float> > valueObserver;
        std::shared_ptr<Observer<RangeF> > rangeObserver;
    };

    void FloatEdit::_init(
        const std::shared_ptr<Context>& context,
        const std::shared_ptr<FloatModel>& model,
        const std::shared_ptr<IWidget>& parent)
    {
        IContainer::_init(context, "ftk::FloatEdit", parent);
        FTK_P();

        p.model = model;

        p.lineEdit = LineEdit::create(context, shared_from_this());
        p.lineEdit->setTextInputType(TextInputType::Number);
        p.lineEdit->setSelectAllOnFocus(true);
        p.lineEdit->getModel()->setRegex("[0-9\\-\\.]+");
        p.lineEdit->setFont(FontType::Mono);
        p.lineEdit->setFormat(p.format);

        p.incButtons = IncButtons::create(context);

        p.layout = HorizontalLayout::create(context);
        _setWidget(p.layout);
        p.layout->setSpacingRole(SizeRole::SpacingTool);
        p.lineEdit->setParent(p.layout);
        p.incButtons->setParent(p.layout);

        p.lineEdit->setCallback(
            [this](const std::string& value)
            {
                _p->model->setValueSoft(std::atof(value.c_str()));
                _textUpdate();
            });
        p.lineEdit->setFocusCallback(
            [this](bool value)
            {
                if (!value)
                {
                    _textUpdate();
                }
            });

        p.incButtons->setIncCallback(
            [this]
            {
                _p->model->step();
            });
        p.incButtons->setDecCallback(
            [this]
            {
                _p->model->stepDec();
            });

        p.valueObserver = Observer<float>::create(
            p.model->observeValue(),
            [this](float value)
            {
                FTK_P();
                _textUpdate();
                if (p.callback)
                {
                    p.callback(value);
                }
            });

        p.rangeObserver = Observer<RangeF>::create(
            p.model->observeRange(),
            [this](const RangeF&)
            {
                _formatUpdate();
                setSizeUpdate();
                _textUpdate();
            });

        _textUpdate();
    }

    FloatEdit::FloatEdit() :
        _p(new Private)
    {}

    FloatEdit::~FloatEdit()
    {}

    std::shared_ptr<FloatEdit> FloatEdit::create(
        const std::shared_ptr<Context>& context,
        const std::shared_ptr<IWidget>& parent)
    {
        auto out = std::shared_ptr<FloatEdit>(new FloatEdit);
        out->_init(context, FloatModel::create(), parent);
        return out;
    }

    std::shared_ptr<FloatEdit> FloatEdit::create(
        const std::shared_ptr<Context>& context,
        const std::shared_ptr<FloatModel>& model,
        const std::shared_ptr<IWidget>& parent)
    {
        auto out = std::shared_ptr<FloatEdit>(new FloatEdit);
        out->_init(context, model, parent);
        return out;
    }

    const std::shared_ptr<FloatModel>& FloatEdit::getModel() const
    {
        return _p->model;
    }

    float FloatEdit::getValue() const
    {
        return _p->model->getValue();
    }

    void FloatEdit::setValue(float value)
    {
        FTK_P();
        p.model->setValue(value);
    }

    void FloatEdit::setCallback(const std::function<void(float)>& value)
    {
        _p->callback = value;
    }

    const RangeF& FloatEdit::getRange() const
    {
        return _p->model->getRange();
    }

    void FloatEdit::setRange(const RangeF& value)
    {
        FTK_P();
        p.model->setRange(value);
    }

    void FloatEdit::setRange(float min, float max)
    {
        setRange(RangeF(min, max));
    }

    float FloatEdit::getStep() const
    {
        return _p->model->getStep();
    }

    void FloatEdit::setStep(float value)
    {
        _p->model->setStep(value);
    }

    float FloatEdit::getLargeStep() const
    {
        return _p->model->getLargeStep();
    }

    void FloatEdit::setLargeStep(float value)
    {
        _p->model->setLargeStep(value);
    }

    float FloatEdit::getDefault() const
    {
        return _p->model->getDefault();
    }

    void FloatEdit::setDefault(float value)
    {
        _p->model->setDefault(value);
    }

    int FloatEdit::getPrecision() const
    {
        return _p->precision;
    }

    void FloatEdit::setPrecision(int value)
    {
        FTK_P();
        if (value == p.precision)
            return;
        p.precision = value;
        _formatUpdate();
        _textUpdate();
    }

    const std::string& FloatEdit::getFormat() const
    {
        return _p->format;
    }

    void FloatEdit::setFormat(const std::string& value)
    {
        FTK_P();
        if (value == p.format)
            return;
        p.format = value;
        _formatUpdate();
    }

    FontType FloatEdit::getFont() const
    {
        return _p->lineEdit->getFont();
    }

    void FloatEdit::setFont(FontType value)
    {
        _p->lineEdit->setFont(value);
    }

    void FloatEdit::takeKeyFocus()
    {
        _p->lineEdit->takeKeyFocus();
    }
    
    

    

    void FloatEdit::scrollEvent(ScrollEvent& event)
    {
        FTK_P();
        if (p.lineEdit->hasKeyFocus())
        {
            event.accept = true;
            const float step = event.modifiers & static_cast<int>(KeyModifier::Shift) ?
                p.model->getLargeStep() :
                p.model->getStep();
            p.model->setValue(p.model->getValue() + step * event.value.y);
        }
    }

    void FloatEdit::keyPressEvent(KeyEvent& event)
    {
        FTK_P();
        if (isEnabled() &&
            p.lineEdit->hasKeyFocus() &&
            p.model &&
            0 == event.modifiers)
        {
            switch (event.key)
            {
            case Key::Down:
                event.accept = true;
                p.model->stepDec();
                break;
            case Key::Up:
                event.accept = true;
                p.model->step();
                break;
            case Key::PageUp:
                event.accept = true;
                p.model->largeStep();
                break;
            case Key::PageDown:
                event.accept = true;
                p.model->largeStepDec();
                break;
            default: break;
            }
        }
    }

    void FloatEdit::keyReleaseEvent(KeyEvent& event)
    {
        event.accept = true;
    }

    void FloatEdit::_formatUpdate()
    {
        FTK_P();
        // The field has the room its format asks for, and more where the
        // ends of the range, written as the value is, are longer: a
        // number that did not fit was cut off. No more than so many
        // characters, which a range without limits would otherwise ask
        // for.
        const size_t max = 24;
        size_t size = p.format.size();
        if (p.model)
        {
            const RangeF& range = p.model->getRange();
            for (const float value : { range.min(), range.max() })
            {
                if (std::isfinite(value))
                {
                    size = std::max(
                        size,
                        Format("{0}").arg(value, p.precision).str().size());
                }
            }
        }
        size = std::min(size, std::max(max, p.format.size()));
        p.lineEdit->setFormat(
            size > p.format.size() ? std::string(size, '0') : p.format);
    }

    void FloatEdit::_textUpdate()
    {
        FTK_P();
        std::string text;
        if (p.model)
        {
            text = Format("{0}").arg(p.model->getValue(), p.precision);
        }
        p.lineEdit->setText(text);
    }

    struct FloatResetButton::Private
    {
        std::shared_ptr<FloatModel> model;

        std::shared_ptr<ToolButton> resetButton;

        std::shared_ptr<Observer<float> > valueObserver;
        std::shared_ptr<Observer<bool> > hasDefaultObserver;
        std::shared_ptr<Observer<float> > defaultObserver;
    };

    void FloatResetButton::_init(
        const std::shared_ptr<Context>& context,
        const std::shared_ptr<FloatModel>& model,
        const std::shared_ptr<IWidget>& parent)
    {
        IContainer::_init(context, "ftk::FloatResetButton", parent);
        FTK_P();

        p.model = model;

        p.resetButton = ToolButton::create(context);
        _setWidget(p.resetButton);
        p.resetButton->setIcon("Reset");
        p.resetButton->setTooltip("Reset to the default value");

        p.resetButton->setClickedCallback(
            [this]
            {
                _p->model->setDefault();
            });

        p.valueObserver = Observer<float>::create(
            p.model->observeValue(),
            [this](float)
            {
                _widgetUpdate();
            });

        p.hasDefaultObserver = Observer<bool>::create(
            p.model->observeHasDefault(),
            [this](bool)
            {
                _widgetUpdate();
            });

        p.defaultObserver = Observer<float>::create(
            p.model->observeDefault(),
            [this](float)
            {
                _widgetUpdate();
            });
    }

    FloatResetButton::FloatResetButton() :
        _p(new Private)
    {}

    FloatResetButton::~FloatResetButton()
    {}

    std::shared_ptr<FloatResetButton> FloatResetButton::create(
        const std::shared_ptr<Context>& context,
        const std::shared_ptr<FloatModel>& model,
        const std::shared_ptr<IWidget>& parent)
    {
        auto out = std::shared_ptr<FloatResetButton>(new FloatResetButton);
        out->_init(context, model, parent);
        return out;
    }

    

    

    void FloatResetButton::_widgetUpdate()
    {
        FTK_P();
        setVisible(p.model->hasDefault());
        setEnabled(p.model->getValue() != p.model->getDefault());
    }
}