[![License](https://img.shields.io/badge/License-BSD%203--Clause-blue.svg)](https://opensource.org/licenses/BSD-3-Clause)
[![Build Status](https://github.com/grizzlypeak3d/feather-tk/actions/workflows/ci-workflow.yml/badge.svg)](https://github.com/grizzlypeak3d/feather-tk/actions/workflows/ci-workflow.yml)
[![Web](https://github.com/grizzlypeak3d/feather-tk/actions/workflows/web-workflow.yml/badge.svg)](https://grizzlypeak3d.github.io/feather-tk/widgets/index.html)
[![PyPI](https://img.shields.io/pypi/v/feather-tk.svg)](https://pypi.org/project/feather-tk/)

# ![feather-tk Icon](https://raw.githubusercontent.com/grizzlypeak3d/feather-tk/main/etc/Icons/feather_tk_32.png)&nbsp;feather-tk

A lightweight toolkit for building professional tools for film, VFX, and
animation, in C++ or Python.

It is built for media production software, with high-bit-depth color and
multi-monitor HiDPI support, and it powers
[DJV](https://github.com/grizzlypeak3d/DJV).

```sh
pip install feather-tk
```

**[Try it in your browser](https://grizzlypeak3d.github.io/feather-tk/widgets/index.html)** --
the widget gallery runs in WebAssembly.

[![Widget gallery example](https://raw.githubusercontent.com/grizzlypeak3d/feather-tk/main/etc/Images/widgets.png)](https://grizzlypeak3d.github.io/feather-tk/widgets/index.html)


## Features

- Widgets: layouts, buttons, sliders, numeric editors, menus, tool bars,
  a file browser, dialogs, tabs, scroll areas, and an MDI canvas
- Observable state, and actions shared by menus, tool bars, and
  keyboard shortcuts
- Dark, light, and custom styles
- HiDPI and multiple monitors
- Widget layouts loaded from JSON
- OpenGL 4.1 and OpenGL ES 3
- C++ and Python
- Applications run headless, write screenshots, and drive their own UI
  from scripts, for testing
- Linux, macOS, Windows, and the browser
- BSD-3-Clause licensed

feather-tk is a toolkit for media applications -- players, viewers,
review tools -- not a general application framework; see
[what is out of scope][overview].


## Used in production

| Project | Description |
| --- | --- |
| [DJV](https://github.com/grizzlypeak3d/DJV) | Open source image sequence player for high-resolution film, VFX and animation workflows |
| [tlRender](https://github.com/grizzlypeak3d/tlRender) | Library for building playback and review applications for VFX, film, and animation |
| [toucan](https://github.com/OpenTimelineIO/toucan) | Software renderer for OpenTimelineIO timelines |


## Quick start

A window with a text label, in Python:

```python
import feather_tk as ftk
import sys

# Create the context and application.
context = ftk.Context()
app = ftk.App(context, sys.argv, "simple", "Simple example")
if app.hasCmdLineHelp:
    sys.exit(0)

# Create a window.
window = ftk.MainWindow(context, app, ftk.Size2I(1280, 960))

# Create a label, centered in the window: the layout centers it across,
# and the spacers center it along.
layout = ftk.VerticalLayout(context)
spacer = ftk.Spacer(context, ftk.Orientation.Vertical, layout)
spacer.setStretch(ftk.Stretch.Expanding)
label = ftk.Label(context, "Hello world", layout)
label.fontSize = 64
label.hAlign = ftk.HAlign.Center
spacer = ftk.Spacer(context, ftk.Orientation.Vertical, layout)
spacer.setStretch(ftk.Stretch.Expanding)
window.widget = layout

# Run the application.
app.run()

# Clean up.
window = None
app = None
```

<details>
<summary>The same window in C++</summary>

```cpp
#include <ftk/UI/App.h>
#include <ftk/UI/Label.h>
#include <ftk/UI/MainWindow.h>
#include <ftk/UI/RowLayout.h>
#include <ftk/UI/Spacer.h>

using namespace ftk;

int main(int argc, char** argv)
{
    try
    {
        // Create the context and application.
        auto context = Context::create();
        auto app = App::create(context, argc, argv, "simple", "Simple example.");
        if (app->hasCmdLineHelp())
            return 0;

        // Create a window.
        auto window = MainWindow::create(context, app, Size2I(1280, 960));

        // Create a label, centered in the window: the layout centers it
        // across, and the spacers center it along.
        auto layout = VerticalLayout::create(context);
        auto spacer = Spacer::create(context, Orientation::Vertical, layout);
        spacer->setStretch(Stretch::Expanding);
        auto label = Label::create(context, "Hello world", layout);
        label->setFontSize(64);
        label->setHAlign(HAlign::Center);
        spacer = Spacer::create(context, Orientation::Vertical, layout);
        spacer->setStretch(Stretch::Expanding);
        window->setWidget(layout);

        // Run the application.
        app->run();
    }
    catch (const std::exception& e)
    {
        std::cout << "ERROR: " << e.what() << std::endl;
        return 1;
    }
    return 0;
}
```

</details>

The [examples][examples] include an image viewer, a 3D object viewer, a
text editor, and a gallery of the widgets.


## Building

Clone the repository and run the super build script for the platform,
which builds the dependencies and then feather-tk:

```sh
git clone https://github.com/grizzlypeak3d/feather-tk.git
sh feather-tk/sbuild-linux.sh    # or sbuild-macos.sh, or sbuild-win.bat
```

[Building][building] has the requirements for each platform.


## Documentation

* [Overview][overview]: the features in more detail, what is out of
  scope, and the architecture
* [Examples][examples-doc]: screenshots and what each example shows
* [Widgets from JSON][json]
* [Python][python]: the wheel, and building against it
* [Building][building]: dependencies, Linux, macOS, and Windows

[overview]: https://github.com/grizzlypeak3d/feather-tk/blob/main/docs/Overview.md
[examples-doc]: https://github.com/grizzlypeak3d/feather-tk/blob/main/docs/Examples.md
[json]: https://github.com/grizzlypeak3d/feather-tk/blob/main/docs/WidgetsFromJSON.md
[python]: https://github.com/grizzlypeak3d/feather-tk/blob/main/docs/Python.md
[building]: https://github.com/grizzlypeak3d/feather-tk/blob/main/docs/Building.md
[examples]: https://github.com/grizzlypeak3d/feather-tk/tree/main/examples
