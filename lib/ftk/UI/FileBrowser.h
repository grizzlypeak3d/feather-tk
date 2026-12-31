// SPDX-License-Identifier: BSD-3-Clause
// Copyright Contributors to the feather-tk project.

#pragma once

#include <ftk/UI/Export.h>
#include <ftk/UI/IDialog.h>

#include <ftk/Core/ISystem.h>
#include <ftk/Core/Image.h>
#include <ftk/Core/Path.h>

#include <filesystem>
#include <future>
#include <map>

namespace ftk
{
    class App;
    class FileBrowserView;
    class RecentFilesModel;

    //! \name File Widgets
    ///@{

    //! File browser mode.
    enum class FTK_UI_API_TYPE FileBrowserMode
    {
        Open,
        Save,
        Dir,

        Count,
        First = Open
    };
    FTK_ENUM(FTK_UI_API, FileBrowserMode);

    //! File browser thumbnails.
    //!
    //! How large the thumbnails are, and whether to ask for them at all:
    //! reading them is work, and a directory on the other end of a network
    //! is somewhere that work is felt.
    enum class FTK_UI_API_TYPE FileBrowserThumbnails
    {
        Off,
        Small,
        Medium,
        Large,

        Count,
        First = Off
    };
    FTK_ENUM(FTK_UI_API, FileBrowserThumbnails);

    //! File browser layout: how the files are arranged.
    enum class FTK_UI_API_TYPE FileBrowserLayout
    {
        //! A row for each file, with its name and details beside a
        //! thumbnail.
        List,

        //! A grid of larger thumbnails with the names under them, for
        //! finding a file by its picture.
        Tiles,

        Count,
        First = List
    };
    FTK_ENUM(FTK_UI_API, FileBrowserLayout);

    //! Get the height of a thumbnail, from the style's size for one.
    FTK_UI_API int getThumbnailHeight(FileBrowserThumbnails, int sizeRole);

    //! File browser options.
    struct FTK_UI_API_TYPE FileBrowserOptions
    {
        //! How the directory is listed: the sort order, sequences and hidden
        //! files.
        DirListOptions              dirList;
        FileBrowserThumbnails       thumbnails   = FileBrowserThumbnails::Medium;
        FileBrowserLayout           layout       = FileBrowserLayout::List;
        //! Whether the side panel is shown, with the drives, shortcuts, recent
        //! directories and settings.
        bool                        panel        = true;
        //! Whether the path is shown as text to edit rather than as a button
        //! for each directory.
        bool                        pathEditable = false;
        //! Which sections of the side panel are open, by name.
        std::map<std::string, bool> bellows =
        {
            { "Drives",    true },
            { "Shortcuts", true },
            { "Recent",    true },
            { "Settings",  false }
        };

        bool operator == (const FileBrowserOptions&) const = default;
    };

    //! File browser thumbnail request.
    struct FTK_UI_API_TYPE FileBrowserThumbnailRequest
    {
        uint64_t id = 0;
        std::future<std::shared_ptr<Image> > future;
    };

    //! Base class for file browser thumbnails.
    //!
    //! Reading the images is not something ftk can do; an application that
    //! can registers an implementation of this with FileBrowserSystem, and
    //! the browser shows thumbnails in place of the file icons.
    class FTK_UI_API_TYPE IFileBrowserThumbnails
    {
    public:
        FTK_UI_API virtual ~IFileBrowserThumbnails() = 0;

        //! Get whether a thumbnail can be made for the given path. Asked of
        //! every entry in a directory, so this is meant to be as cheap as
        //! looking at the extension rather than opening the file.
        virtual bool isSupported(const Path&) const = 0;

        //! Request a thumbnail of the given height. The future carries a null
        //! image when the file turned out to have nothing to show.
        virtual FileBrowserThumbnailRequest request(const Path&, int height) = 0;

        //! Cancel requests. The browser cancels what scrolls out of view, so
        //! this is asked for often and with ids that may already be finished.
        virtual void cancelRequests(const std::vector<uint64_t>&) = 0;
    };

    //! A group of file extensions offered as one choice, e.g. "Images".
    struct FTK_UI_API_TYPE FileBrowserExtGroup
    {
        //! The name the group is offered under, e.g. "Images".
        std::string label;
        //! The extensions in the group, e.g. ".png".
        std::vector<std::string> exts;

        bool operator == (const FileBrowserExtGroup&) const = default;
    };

    //! File browser model: the current path and its history, the options and
    //! the extensions.
    class FTK_UI_API_TYPE FileBrowserModel : public std::enable_shared_from_this<FileBrowserModel>
    {
    public:
        FileBrowserModel(const std::shared_ptr<Context>&);

    public:
        FTK_UI_API ~FileBrowserModel();

        //! Create a new model.
        FTK_UI_API static std::shared_ptr<FileBrowserModel> create(
            const std::shared_ptr<Context>&);

        //! Get the current path.
        FTK_UI_API const std::filesystem::path& getPath() const;

        //! Observe the current path.
        FTK_UI_API std::shared_ptr<IObservable<std::filesystem::path> > observePath() const;

        //! Set the current path.
        FTK_UI_API void setPath(const std::filesystem::path&);

        //! Set the current path.
        //!
        //! The name is UTF-8, which is what a path read back from the
        //! settings holds. Without this overload the conversion is left to
        //! the implementation, and on Windows that reads a narrow string as
        //! the active code page.
        FTK_UI_API void setPath(const std::string&);

        //! Go forward to the next path.
        FTK_UI_API void forward();

        //! Observe whether there is a next path.
        FTK_UI_API std::shared_ptr<IObservable<bool> > observeHasForward() const;

        //! Go back to the previous path.
        FTK_UI_API void back();

        //! Observe whether there is a previous path.
        FTK_UI_API std::shared_ptr<IObservable<bool> > observeHasBack() const;

        //! Get the options.
        FTK_UI_API const FileBrowserOptions& getOptions() const;

        //! Observe the options.
        FTK_UI_API std::shared_ptr<IObservable<FileBrowserOptions> > observeOptions() const;

        //! Set the options.
        FTK_UI_API void setOptions(const FileBrowserOptions&);

        //! Get the extensions.
        FTK_UI_API const std::vector<std::string>& getExts() const;

        //! Observe the extensions.
        FTK_UI_API std::shared_ptr<IObservableList<std::string> > observeExts() const;

        //! Set the extensions.
        FTK_UI_API void setExts(const std::vector<std::string>&);

        //! Get the current extension.
        FTK_UI_API const std::string& getExt() const;

        //! Observe the current extension.
        FTK_UI_API std::shared_ptr<IObservable<std::string> > observeExt() const;

        //! Set the current extension.
        FTK_UI_API void setExt(const std::string&);

        //! Get the extension groups.
        FTK_UI_API const std::vector<FileBrowserExtGroup>& getExtGroups() const;

        //! Observe the extension groups.
        FTK_UI_API std::shared_ptr<IObservableList<FileBrowserExtGroup> > observeExtGroups() const;

        //! Set groups of extensions, each offered as one choice, e.g.
        //! "Images". Given groups, the extensions combo box offers them in
        //! place of the single extensions, which a long list of formats
        //! makes too many to choose from; the search box still finds one.
        FTK_UI_API void setExtGroups(const std::vector<FileBrowserExtGroup>&);

        //! Get the current extension group, by label; empty for none.
        FTK_UI_API const std::string& getExtGroup() const;

        //! Observe the current extension group.
        FTK_UI_API std::shared_ptr<IObservable<std::string> > observeExtGroup() const;

        //! Set the current extension group, by label. A group and a single
        //! extension are alternatives: setting one clears the other.
        FTK_UI_API void setExtGroup(const std::string&);

        //! Get the extension filter.
        FTK_UI_API const std::vector<std::string>& getExtsFilter() const;

        //! Get the label for the extension filter.
        FTK_UI_API const std::string& getExtsFilterLabel() const;

        //! Set an extension filter, e.g. { ".djvr" }. Unlike setExts(), which
        //! only fills the extensions combo box and leaves "*.*" showing every
        //! file, a filter restricts the listing: the combo box narrows within
        //! it. The label names the filter in place of "*.*".
        FTK_UI_API void setExtsFilter(
            const std::vector<std::string>&,
            const std::string& label = std::string());

    private:
        FTK_PRIVATE();
    };

    //! File browser widget.
    class FTK_UI_API_TYPE FileBrowserWidget : public IMouseWidget
    {
    protected:
        FTK_UI_API void _init(
            const std::shared_ptr<Context>&,
            const std::filesystem::path&,
            FileBrowserMode,
            const std::shared_ptr<FileBrowserModel>& model,
            const std::shared_ptr<IWidget>& parent);

        FileBrowserWidget();

    public:
        FTK_UI_API virtual ~FileBrowserWidget();

        //! Create a new widget.
        FTK_UI_API static std::shared_ptr<FileBrowserWidget> create(
            const std::shared_ptr<Context>&,
            const std::filesystem::path& = std::filesystem::path(),
            FileBrowserMode = FileBrowserMode::Open,
            const std::shared_ptr<FileBrowserModel>& model = nullptr,
            const std::shared_ptr<IWidget>& parent = nullptr);

        //! Set the callback.
        FTK_UI_API void setCallback(const std::function<void(const std::vector<Path>&)>&);

        //! Set the selection callback: what is selected, as it changes,
        //! before anything is chosen. For an owner whose view follows the
        //! selection, the way a preview does.
        FTK_UI_API void setSelectCallback(const std::function<void(const std::vector<Path>&)>&);

        //! Set the cancel callback.
        FTK_UI_API void setCancelCallback(const std::function<void(void)>&);

        //! Get the file name, which saving types.
        FTK_UI_API std::string getFileName() const;

        //! Set the file name: a suggested name for saving.
        FTK_UI_API void setFileName(const std::string&);

        //! Get whether more than one file can be selected.
        FTK_UI_API bool isMultiple() const;

        //! Set whether more than one file can be selected.
        FTK_UI_API void setMultiple(bool);

        //! Get the file browser model.
        FTK_UI_API const std::shared_ptr<FileBrowserModel>& getModel() const;

        //! Get the recent files model.
        FTK_UI_API const std::shared_ptr<RecentFilesModel>& getRecentFilesModel() const;

        //! Set the recent files model.
        FTK_UI_API void setRecentFilesModel(const std::shared_ptr<RecentFilesModel>&);

        //! Get the file browser view.
        FTK_UI_API std::shared_ptr<FileBrowserView> getView() const;

        //! Get whether the pin is shown.
        FTK_UI_API bool isPinVisible() const;

        //! Set whether the pin is shown.
        //!
        //! Pinning only means anything to a browser in a window of its own:
        //! a dialog that would not close covers what it was opened from
        //! for good.
        FTK_UI_API void setPinVisible(bool);

        //! Get whether the browser is pinned.
        FTK_UI_API bool isPinned() const;

        //! Set whether the browser is pinned.
        FTK_UI_API void setPinned(bool);

        //! Set the pinned callback.
        FTK_UI_API void setPinnedCallback(const std::function<void(bool)>&);

        FTK_UI_API Size2I getSizeHint() const override;
        FTK_UI_API void setGeometry(const Box2I&) override;
        FTK_UI_API void sizeHintEvent(const SizeHintEvent&) override;
        FTK_UI_API void clipEvent(const Box2I&, bool clipped) override;
        FTK_UI_API void drawOverlayEvent(const Box2I&, const DrawEvent&) override;
        FTK_UI_API void keyPressEvent(KeyEvent&) override;

    private:
        void _acceptSave(const std::string& fileName);
        void _accept(const std::vector<Path>&);

        void _optionsUpdate();
        bool _useExtGroups() const;
        void _extsUpdate();

        FTK_PRIVATE();
    };

    //! File browser dialog.
    class FTK_UI_API_TYPE FileBrowser : public IDialog
    {
    protected:
        FTK_UI_API void _init(
            const std::shared_ptr<Context>&,
            const std::string& title,
            const std::filesystem::path&,
            FileBrowserMode,
            const std::shared_ptr<FileBrowserModel>& model,
            const std::shared_ptr<IWidget>& parent);

        FileBrowser();

    public:
        FTK_UI_API virtual ~FileBrowser();

        //! Create a new dialog.
        FTK_UI_API static std::shared_ptr<FileBrowser> create(
            const std::shared_ptr<Context>&,
            const std::string& title = "Open",
            const std::filesystem::path& = std::filesystem::path(),
            FileBrowserMode = FileBrowserMode::Open,
            const std::shared_ptr<FileBrowserModel>& model = nullptr,
            const std::shared_ptr<IWidget>& parent = nullptr);

        //! Set the callback.
        FTK_UI_API void setCallback(const std::function<void(const std::vector<Path>&)>&);

        //! Get the file name, which saving types.
        FTK_UI_API std::string getFileName() const;

        //! Set the file name: a suggested name for saving.
        FTK_UI_API void setFileName(const std::string&);

        //! Get whether more than one file can be selected.
        FTK_UI_API bool isMultiple() const;

        //! Set whether more than one file can be selected.
        FTK_UI_API void setMultiple(bool);

        //! Get the file browser model.
        FTK_UI_API const std::shared_ptr<FileBrowserModel>& getModel() const;

        //! Get the recent files model.
        FTK_UI_API const std::shared_ptr<RecentFilesModel>& getRecentFilesModel() const;

        //! Set the recent files model.
        FTK_UI_API void setRecentFilesModel(const std::shared_ptr<RecentFilesModel>&);

        FTK_UI_API virtual std::shared_ptr<IWidget> getKeyFocus() const override;

    private:
        FTK_PRIVATE();
    };

    //! File browser open options.
    struct FTK_UI_API_TYPE FileBrowserOpenOptions
    {
        //! The title of the browser.
        std::string           title = "Open";

        //! The directory to open at. Empty stays wherever the browser was
        //! last left, or where one with the same purpose was.
        std::filesystem::path path;

        //! What the browser is opened for ("Media", "LUT"), to remember
        //! the directory by: with no path given, the browser opens in the
        //! directory a file was last chosen from for the same purpose,
        //! rather than wherever any browser was last left. Empty remembers
        //! nothing of its own. See FileBrowserSystem::getDirs().
        std::string purpose;

        //! Whether a file is opened or saved, or a directory chosen.
        FileBrowserMode       mode = FileBrowserMode::Open;

        //! A suggested file name for saving.
        std::string           fileName;

        //! Restrict the listing to these extensions, e.g. { ".djvr" }. Empty
        //! shows every file.
        std::vector<std::string> extensions;

        //! Names the group of extensions: the filter group in the native
        //! dialog, and the entry shown in place of "*.*" in the built-in one.
        std::string           extensionsLabel = "Supported";

        //! Allow more than one file to be chosen. Only meaningful when
        //! opening; there is one file to save to and one directory to pick.
        bool                  multiple = false;
        //! The built-in browser, whatever the native setting: for a
        //! choice the system's dialog cannot offer, such as an image
        //! sequence as one entry.
        bool                  builtIn = false;

        //! Where a saved file was put, where saving takes two steps: on
        //! iOS the file is written to the path the callback is given, in
        //! the application's own files, and the system's picker then moves
        //! it to the place the user chooses and answers here with that
        //! place. Empty when the picker is cancelled, and the file written
        //! is removed. Not called on the desktop, whose save dialog gives
        //! the final path in one go.
        std::function<void(const Path&)> saved;
    };

    //! File browser system.
    class FTK_UI_API_TYPE FileBrowserSystem : public ISystem
    {
    protected:
        FileBrowserSystem(const std::shared_ptr<Context>&);

    public:
        FTK_UI_API virtual ~FileBrowserSystem();

        //! Create a new system.
        FTK_UI_API static std::shared_ptr<FileBrowserSystem> create(
            const std::shared_ptr<Context>&);

        //! Open the file browser.
        FTK_UI_API void open(
            const std::shared_ptr<IWindow>&,
            const std::function<void(const Path&)>&,
            const FileBrowserOpenOptions& = FileBrowserOpenOptions());

        //! Open the file browser for more than one file. Set
        //! FileBrowserOpenOptions::multiple for the choosing to allow it;
        //! without that this reports the one file chosen.
        FTK_UI_API void open(
            const std::shared_ptr<IWindow>&,
            const std::function<void(const std::vector<Path>&)>&,
            const FileBrowserOpenOptions& = FileBrowserOpenOptions());

        //! Get whether the native file dialog can be used.
        //!
        //! It is not built everywhere: it means linking to the desktop's own
        //! file dialog, which is not wanted on every platform. Where it is
        //! not built, setNativeFileDialog() is remembered but has no effect.
        FTK_UI_API bool isNativeFileDialogAvailable() const;

        //! Get whether the native file dialog is used.
        FTK_UI_API bool isNativeFileDialog() const;

        //! Set whether the native file dialog is used.
        FTK_UI_API void setNativeFileDialog(bool);

        //! Get whether the file browser is shown in a window of its own.
        FTK_UI_API bool isFloating() const;

        //! Get whether the browser stays open once a file is chosen.
        FTK_UI_API bool isPinned() const;

        //! Set whether the browser stays open once a file is chosen.
        //!
        //! Only a floating browser can be pinned. Choosing reports the file
        //! and leaves the browser up, so that a run of files can be opened
        //! one after another without asking for the browser each time.
        FTK_UI_API void setPinned(bool);

        //! Set whether the file browser is shown in a window of its own.
        //!
        //! The dialog covers the window it was opened from, which hides
        //! whatever the choice is being made about. A floating browser
        //! leaves it visible and usable. Takes effect the next time the
        //! browser is opened, and has no bearing on the native dialog,
        //! which is a window of its own either way.
        FTK_UI_API void setFloating(bool);

        //! Get the size a floating file browser opens at.
        //!
        //! While one is open this is the size it has been resized to, so
        //! that an application saving this gets the size the browser was
        //! left at rather than the one it was given.
        FTK_UI_API Size2I getWindowSize() const;

        //! Set the size a floating file browser opens at.
        FTK_UI_API void setWindowSize(const Size2I&);

        //! Close the file browser if it is floating.
        //!
        //! A window of its own is not a child of anything, so it outlives
        //! the window it was opened from unless something closes it.
        FTK_UI_API void close();

        //! Get the file browser model.
        FTK_UI_API const std::shared_ptr<FileBrowserModel>& getModel() const;

        //! Get the recent directories model.
        //!
        //! What the browser's recent list shows. The directory of every
        //! choice made in the browser is added to it, whatever the choice was
        //! for -- a LUT's as well as a movie's -- and it is a list of its own,
        //! apart from an application's recent files, so those choices do not
        //! join them. An application that opens files some other way, from
        //! the command line or by drag and drop, adds their directories here
        //! itself if the browser is to offer them.
        FTK_UI_API const std::shared_ptr<RecentFilesModel>& getRecentDirsModel() const;

        //! Set the recent directories model, for an application that keeps
        //! the list between runs.
        FTK_UI_API void setRecentDirsModel(const std::shared_ptr<RecentFilesModel>&);

        //! Get the directory a file was last chosen from for each purpose;
        //! see FileBrowserOpenOptions::purpose.
        FTK_UI_API const std::map<std::string, std::filesystem::path>& getDirs() const;

        //! Set the directories of the purposes, for an application that
        //! keeps them between runs.
        FTK_UI_API void setDirs(const std::map<std::string, std::filesystem::path>&);

        //! Get the thumbnails.
        FTK_UI_API const std::shared_ptr<IFileBrowserThumbnails>& getThumbnails() const;

        //! Set the thumbnails. Without one the browser shows file icons.
        FTK_UI_API void setThumbnails(const std::shared_ptr<IFileBrowserThumbnails>&);

    private:
        void _addRecentDirs(const std::vector<Path>&, FileBrowserMode);
        void _openDialog(
            const std::shared_ptr<Context>&,
            const std::shared_ptr<IWindow>&,
            const std::function<void(const std::vector<Path>&)>&,
            const FileBrowserOpenOptions&,
            const std::shared_ptr<FileBrowserModel>&);
        bool _raiseWindow(
            const std::function<void(const std::vector<Path>&)>&,
            const FileBrowserOpenOptions&);
        void _setWindowCallback(
            const std::function<void(const std::vector<Path>&)>&);
        void _openWindow(
            const std::shared_ptr<Context>&,
            const std::shared_ptr<App>&,
            const std::function<void(const std::vector<Path>&)>&,
            const FileBrowserOpenOptions&,
            const std::shared_ptr<FileBrowserModel>&);

        FTK_PRIVATE();
    };

    FTK_UI_API void to_json(nlohmann::json&, const FileBrowserOptions&);

    FTK_UI_API void from_json(const nlohmann::json&, FileBrowserOptions&);

    ///@}
}
