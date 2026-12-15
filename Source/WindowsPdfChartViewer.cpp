#include "WindowsPdfChartViewer.h"
#include "ThemeManager.h"

#include <algorithm>
#include <utility>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Data.Pdf.h>
#include <winrt/Windows.Graphics.Imaging.h>
#include <winrt/Windows.Storage.h>
#include <winrt/Windows.Storage.Streams.h>

namespace {
using namespace winrt::Windows::Data::Pdf;
using namespace winrt::Windows::Graphics::Imaging;
using namespace winrt::Windows::Storage;
using namespace winrt::Windows::Storage::Streams;

constexpr int maxRasterDimension = 3072;
constexpr std::size_t cachedPageCount = 3;

juce::ThreadPool& pdfWorker() {
    static juce::ThreadPool pool(1);
    return pool;
}

struct WindowsRuntime {
    WindowsRuntime() { winrt::init_apartment(winrt::apartment_type::multi_threaded); }
    ~WindowsRuntime() { winrt::uninit_apartment(); }
};

PdfDocument openDocument(const juce::File& file) {
    const auto storageFile = StorageFile::GetFileFromPathAsync(
        winrt::hstring(file.getFullPathName().toWideCharPointer())).get();
    return PdfDocument::LoadFromFileAsync(storageFile).get();
}
}

struct PdfChartViewer::Renderer {
    // Only the PDF worker opens documents and renders their pages.
    Page render(const juce::File& file, juce::Time modified, int index, int width) {
        Page result;
        result.requestedWidth = width;
        try {
            const WindowsRuntime apartment;
            if (!document || file != loadedFile || modified != modifiedTime) {
                document = nullptr;
                document = openDocument(file);
                loadedFile = file;
                modifiedTime = modified;
            }

            result.count = static_cast<int>(document.PageCount());
            if (result.count == 0)
                return result;

            result.index = juce::jlimit(0, result.count - 1, index);
            const auto page = document.GetPage(static_cast<uint32_t>(result.index));
            const auto size = page.Size();
            if (size.Width <= 0 || size.Height <= 0)
                return result;

            PdfPageRenderOptions options;
            options.BitmapEncoderId(BitmapEncoder::PngEncoderId());
            const auto maxWidth = maxRasterDimension * juce::jmin(1.0f, size.Width / size.Height);
            options.DestinationWidth(static_cast<uint32_t>(juce::jmax(1.0f, juce::jmin(float(width), maxWidth))));

            InMemoryRandomAccessStream stream;
            const auto operation = page.RenderToStreamAsync(stream, options);
            operation.get();
            DataReader reader(stream.GetInputStreamAt(0));
            const auto bytes = static_cast<uint32_t>(stream.Size());
            if (bytes > 0 && reader.LoadAsync(bytes).get() == bytes) {
                juce::MemoryBlock png(bytes);
                reader.ReadBytes({ static_cast<uint8_t*>(png.getData()), bytes });
                result.image = juce::ImageFileFormat::loadFrom(png.getData(), png.getSize());
            }
        } catch (const winrt::hresult_error&) {
            // Windows reports corrupt documents, locked files and render failures here.
        }
        return result;
    }

    PdfDocument document{ nullptr };
    juce::File loadedFile;
    juce::Time modifiedTime;
};

PdfChartViewer::PdfChartViewer() {
    setOpaque(true);
    setWantsKeyboardFocus(true);
    canvas.addAndMakeVisible(imageComponent);
    viewport.setViewedComponent(&canvas, false);
    viewport.setScrollOnDragMode(juce::Viewport::ScrollOnDragMode::all);
    viewport.addMouseListener(this, true);
    addChildComponent(viewport);
}

void PdfChartViewer::validatePdf(juce::File file, std::function<void(bool)> onValidated) {
    pdfWorker().addJob([file = std::move(file), onValidated = std::move(onValidated)] {
        bool readable = false;
        try {
            const WindowsRuntime apartment;
            readable = openDocument(file).PageCount() > 0;
        } catch (const winrt::hresult_error&) {
        }
        juce::MessageManager::callAsync([onValidated, readable] { onValidated(readable); });
    });
}

void PdfChartViewer::loadPdf(const juce::File& file, int initialPage) {
    const auto modified = file.getLastModificationTime();
    if (file == loadedFile && modified == modifiedTime && file.existsAsFile()) {
        if (pageCount > 0)
            setPage(initialPage);
        else if (rendering) {
            if (currentPage != juce::jmax(0, initialPage)) {
                currentPage = juce::jmax(0, initialPage);
                requestPage();
            }
        } else {
            clear(); // The same file may have been temporarily unreadable.
        }
        if (loadedFile == file)
            return;
    }

    clear();
    if (!file.existsAsFile()) {
        statusText = "Chart missing. Use Find PDF to locate " + file.getFileName() + ".";
        repaint();
        return;
    }

    loadedFile = file;
    modifiedTime = modified;
    renderer = std::make_shared<Renderer>();
    currentPage = juce::jmax(0, initialPage);
    statusText = "Opening PDF chart...";
    requestPage();
}

void PdfChartViewer::clear() {
    stopTimer();
    ++documentVersion;
    loadedFile = juce::File{};
    modifiedTime = juce::Time{};
    currentPage = pageCount = displayedWidth = 0;
    zoom = 1.0f;
    pending = false;
    renderer.reset();
    cache.clear();
    visibleImage = {};
    imageComponent.setImage({});
    viewport.setVisible(false);
    statusText.clear();
    repaint();
}

void PdfChartViewer::nextPage() { setPage(currentPage + 1); }
void PdfChartViewer::prevPage() { setPage(currentPage - 1); }

void PdfChartViewer::setPage(int page) {
    if (pageCount == 0)
        return;
    const int target = juce::jlimit(0, pageCount - 1, page);
    if (target == currentPage)
        return;

    currentPage = target;
    visibleImage = {};
    displayedWidth = 0;
    viewport.setViewPosition(0, 0);
    viewport.setVisible(false);
    statusText = "Rendering PDF page...";
    if (onPageChanged)
        onPageChanged(currentPage, pageCount);
    requestPage();
    repaint();
}

void PdfChartViewer::zoomBy(float factor) {
    if (pageCount == 0)
        return;
    const auto oldBounds = imageComponent.getBounds().toFloat();
    const auto center = viewport.getViewArea().getCentre().toFloat();
    zoom = juce::jlimit(0.25f, 8.0f, zoom * factor);
    layoutPage();
    if (!oldBounds.isEmpty() && visibleImage.isValid()) {
        const auto bounds = imageComponent.getBounds().toFloat();
        const auto anchor = (center - oldBounds.getPosition()) / juce::Point<float>(oldBounds.getWidth(), oldBounds.getHeight());
        const auto newCenter = bounds.getPosition() + anchor * juce::Point<float>(bounds.getWidth(), bounds.getHeight());
        const auto visible = viewport.getViewArea();
        viewport.setViewPosition((newCenter - juce::Point<float>(visible.getWidth() / 2.0f,
                                                                 visible.getHeight() / 2.0f)).roundToInt());
    }
    startTimer(100);
}

void PdfChartViewer::fitPage() {
    zoom = 1.0f;
    layoutPage();
    viewport.setViewPosition(0, 0);
    startTimer(100);
}

void PdfChartViewer::setNightMode(bool enabled) {
    if (nightMode == enabled)
        return;
    nightMode = enabled;
    applyImageDisplay();
}

void PdfChartViewer::paint(juce::Graphics& g) {
    g.fillAll(ThemeManager::get(Theme::Role::sunken));
    if (!viewport.isVisible() && statusText.isNotEmpty()) {
        g.setColour(ThemeManager::get(Theme::Role::textDim));
        g.setFont(juce::FontOptions(15.0f));
        g.drawFittedText(statusText, getLocalBounds().reduced(20), juce::Justification::centred, 3);
    }
}

void PdfChartViewer::resized() {
    viewport.setBounds(getLocalBounds());
    layoutPage();
    if (loadedFile != juce::File{})
        startTimer(100);
}

void PdfChartViewer::layoutPage() {
    const auto area = getLocalBounds().reduced(10);
    if (!visibleImage.isValid() || area.isEmpty())
        return;
    const float fit = juce::jmin(float(area.getWidth()) / visibleImage.getWidth(),
                                float(area.getHeight()) / visibleImage.getHeight());
    const int width = juce::roundToInt(visibleImage.getWidth() * fit * zoom);
    const int height = juce::roundToInt(visibleImage.getHeight() * fit * zoom);
    const int scrollbar = viewport.getScrollBarThickness();
    const bool horizontal = width + 20 > viewport.getWidth();
    const bool vertical = height + 20 > viewport.getHeight() - (horizontal ? scrollbar : 0);
    const int visibleWidth = viewport.getWidth() - (vertical ? scrollbar : 0);
    const bool needsHorizontal = width + 20 > visibleWidth;
    const int visibleHeight = viewport.getHeight() - (needsHorizontal ? scrollbar : 0);
    canvas.setSize(juce::jmax(visibleWidth, width + 20), juce::jmax(visibleHeight, height + 20));
    imageComponent.setBounds((canvas.getWidth() - width) / 2,
                             (canvas.getHeight() - height) / 2, width, height);
}

bool PdfChartViewer::keyPressed(const juce::KeyPress& key) {
    if (key == juce::KeyPress::rightKey || key == juce::KeyPress::pageDownKey || key == juce::KeyPress::spaceKey) {
        nextPage();
        return true;
    }
    if (key == juce::KeyPress::leftKey || key == juce::KeyPress::pageUpKey) {
        prevPage();
        return true;
    }
    return false;
}

void PdfChartViewer::mouseUp(const juce::MouseEvent& event) {
    if (!event.mods.isPopupMenu() && !event.mouseWasDraggedSinceMouseDown() && pageCount > 0) {
        grabKeyboardFocus();
        if (zoom <= 1.0f) {
            const int x = event.getEventRelativeTo(this).x;
            if (x < getWidth() / 3)
                prevPage();
            else if (x > getWidth() * 2 / 3)
                nextPage();
        }
    }
}

int PdfChartViewer::desiredWidth() const {
    const auto* peer = getPeer();
    const auto scale = peer != nullptr ? peer->getPlatformScaleFactor() : 1.0;
    // Use the same width for a cache lookup and a prefetch, even when adjacent
    // pages have different orientations.
    const int pixels = juce::roundToInt((getWidth() - 20) * zoom * scale);
    return juce::jlimit(512, maxRasterDimension, ((pixels + 127) / 128) * 128);
}

void PdfChartViewer::timerCallback() {
    stopTimer();
    requestPage();
}

void PdfChartViewer::requestPage() {
    if (loadedFile == juce::File{})
        return;
    const int width = desiredWidth();
    if (displayedWidth >= width) {
        prefetchNextPage();
        return;
    }
    for (const auto& page : cache) {
        if (page.index == currentPage && page.requestedWidth >= width) {
            displayPage(page);
            prefetchNextPage();
            return;
        }
    }
    if (rendering)
        pending = true;
    else
        startRender(currentPage, width, false);
}

void PdfChartViewer::startRender(int page, int width, bool prefetch) {
    rendering = true;
    juce::Component::SafePointer<PdfChartViewer> safeThis(this);
    pdfWorker().addJob([safeThis, backend = renderer, file = loadedFile, modified = modifiedTime,
                        version = documentVersion, page, width, prefetch] {
        auto result = backend->render(file, modified, page, width);
        juce::MessageManager::callAsync([safeThis, version, result = std::move(result), prefetch]() mutable {
            if (safeThis != nullptr)
                safeThis->finishRender(version, std::move(result), prefetch);
        });
    });
}

void PdfChartViewer::finishRender(std::uint64_t version, Page result, bool prefetch) {
    rendering = false;
    const bool retry = std::exchange(pending, false);
    if (version != documentVersion) {
        if (retry)
            requestPage();
        return;
    }

    const bool firstPage = pageCount == 0;
    const auto expected = result.count > 0 ? juce::jlimit(0, result.count - 1, currentPage) : currentPage;
    const bool current = result.index == expected || result.count == 0;
    if (!prefetch && current) {
        pageCount = result.count;
        if (pageCount > 0)
            currentPage = result.index;
        if (firstPage && onPageChanged)
            onPageChanged(currentPage, pageCount);
        if (result.image.isValid())
            displayPage(result);
        else if (!visibleImage.isValid())
            statusText = pageCount > 0 ? "This PDF page could not be rendered."
                                      : "This PDF could not be opened. Choose an unlocked PDF chart.";
        repaint();
    }

    if (result.image.isValid()) {
        const int index = result.index;
        std::erase_if(cache, [index](const Page& page) { return page.index == index; });
        cache.push_front(std::move(result));
        if (cache.size() > cachedPageCount)
            cache.pop_back();
    }

    if (retry)
        requestPage();
    else if (!prefetch && visibleImage.isValid())
        prefetchNextPage();
}

void PdfChartViewer::displayPage(const Page& page) {
    visibleImage = page.image;
    displayedWidth = page.requestedWidth;
    applyImageDisplay();
    viewport.setVisible(true);
    layoutPage();
}

void PdfChartViewer::applyImageDisplay() {
    if (!visibleImage.isValid()) {
        imageComponent.setImage({});
        return;
    }
    if (!nightMode) {
        imageComponent.setImage(visibleImage, juce::RectanglePlacement::stretchToFit);
        return;
    }

    auto inverted = visibleImage.convertedToFormat(juce::Image::ARGB);
    juce::Image::BitmapData bmp(inverted, juce::Image::BitmapData::readWrite);
    for (int y = 0; y < bmp.height; ++y) {
        auto* row = bmp.getLinePointer(y);
        for (int x = 0; x < bmp.width; ++x) {
            auto* px = reinterpret_cast<juce::PixelARGB*>(row + x * bmp.pixelStride);
            const uint8_t invR = static_cast<uint8_t>(20 + ((255 - px->getRed()) * 216) / 255);
            const uint8_t invG = static_cast<uint8_t>(22 + ((255 - px->getGreen()) * 212) / 255);
            const uint8_t invB = static_cast<uint8_t>(28 + ((255 - px->getBlue()) * 200) / 255);
            px->setARGB(px->getAlpha(), invR, invG, invB);
        }
    }
    imageComponent.setImage(inverted, juce::RectanglePlacement::stretchToFit);
}

void PdfChartViewer::prefetchNextPage() {
    const int next = currentPage + 1;
    if (rendering || zoom > 1.0f || next >= pageCount)
        return;
    const int width = desiredWidth();
    if (std::none_of(cache.begin(), cache.end(), [next, width](const Page& page) {
            return page.index == next && page.requestedWidth >= width;
        }))
        startRender(next, width, true);
}
