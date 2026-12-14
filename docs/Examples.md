# Examples

Image viewer with menus, toolbars, and persistent settings:

![Image viewer example](https://raw.githubusercontent.com/grizzlypeak3d/feather-tk/main/etc/Images/imageview.png)

3D object viewer with offscreen rendering and heads-up display:

![Object viewer example](https://raw.githubusercontent.com/grizzlypeak3d/feather-tk/main/etc/Images/objview.png)

Text editor with multiple documents:

![Text editor example](https://raw.githubusercontent.com/grizzlypeak3d/feather-tk/main/etc/Images/textedit.png)

Gallery of the widgets, layouts, and dialogs --
[run it in your browser](https://grizzlypeak3d.github.io/feather-tk/widgets/index.html):

[![Widget gallery example](https://raw.githubusercontent.com/grizzlypeak3d/feather-tk/main/etc/Images/widgets.png)](https://grizzlypeak3d.github.io/feather-tk/widgets/index.html)

The examples in the [examples/](https://github.com/grizzlypeak3d/feather-tk/tree/main/examples/) directory:

| Example | Demonstrates |
| --- | --- |
| [simple](https://github.com/grizzlypeak3d/feather-tk/tree/main/examples/simple/) | The minimal application: a window and a label |
| [widgets](https://github.com/grizzlypeak3d/feather-tk/tree/main/examples/widgets/) | Gallery of the widgets, layouts, dialogs, and drag and drop; `-tab <name> -screenshot <file>` captures any page |
| [textedit](https://github.com/grizzlypeak3d/feather-tk/tree/main/examples/textedit/) | Application architecture: documents, actions shared between the menus and tool bars, and persistent settings |
| [imageview](https://github.com/grizzlypeak3d/feather-tk/tree/main/examples/imageview/) | A custom image display widget |
| [objview](https://github.com/grizzlypeak3d/feather-tk/tree/main/examples/objview/) | Custom OpenGL rendering inside a widget |
| [panel](https://github.com/grizzlypeak3d/feather-tk/tree/main/examples/panel/) | A tool panel loaded from JSON with the behavior wired up by id |
| [preview](https://github.com/grizzlypeak3d/feather-tk/tree/main/examples/preview/) | Live preview of a widget layout from JSON, reloading as the file is edited |
| [gfx](https://github.com/grizzlypeak3d/feather-tk/tree/main/examples/gfx/) | Procedural drawing |
| [windows](https://github.com/grizzlypeak3d/feather-tk/tree/main/examples/windows/) | Multiple windows |
| [python](https://github.com/grizzlypeak3d/feather-tk/tree/main/examples/python/) | Python counterparts: per-topic scripts, [textedit.py](https://github.com/grizzlypeak3d/feather-tk/tree/main/examples/python/textedit.py) mirroring the C++ textedit for a side by side reading, and [testing.py](https://github.com/grizzlypeak3d/feather-tk/tree/main/examples/python/testing.py), an application that drives and checks itself |

The Python examples mirror the C++ topics. The objview example has no Python
counterpart because the OpenGL layer is deliberately not wrapped; the largest
Python application built on feather-tk is the
[DJV Python example](https://github.com/grizzlypeak3d/DJV/tree/main/examples/python).
