#include "MacPdfChartViewer.h"

#if JUCE_MAC
#import <CoreImage/CoreImage.h>
#import <PDFKit/PDFKit.h>

#include "ThemeManager.h"

namespace {
PDFDocument* openDocument(const juce::File& file) {
    auto* path = [NSString stringWithUTF8String:file.getFullPathName().toRawUTF8()];
    auto* url = [NSURL fileURLWithPath:path];
    return [[[PDFDocument alloc] initWithURL:url] autorelease];
}

bool isReadable(PDFDocument* document) {
    return document != nil && !document.isLocked && document.pageCount > 0;
}
}

PdfChartViewer::PdfChartViewer() {
    setOpaque(true);
    auto* view = [[[PDFView alloc] initWithFrame:NSZeroRect] autorelease];
    view.displayMode = kPDFDisplaySinglePage;
    view.displaysPageBreaks = NO;
    view.autoScales = YES;
    view.minScaleFactor = 0.1;
    view.maxScaleFactor = 8.0;
    nativeView.setView(view);
    addChildComponent(nativeView);

    pageObserver = [[NSNotificationCenter defaultCenter]
        addObserverForName:PDFViewPageChangedNotification object:view queue:nil
        usingBlock:^(NSNotification*) {
            if (!loadingPage && onPageChanged && getPageCount() > 0)
                onPageChanged(getCurrentPage(), getPageCount());
        }];
}

PdfChartViewer::~PdfChartViewer() {
    if (pageObserver != nullptr)
        [[NSNotificationCenter defaultCenter] removeObserver:(id)pageObserver];
}

bool PdfChartViewer::canOpen(const juce::File& file) {
    return file.existsAsFile() && isReadable(openDocument(file));
}

void PdfChartViewer::loadPdf(const juce::File& file, int initialPage) {
    juce::ScopedValueSetter<bool> updatingPage(loadingPage, true);
    auto* view = (PDFView*)nativeView.getView();
    auto modified = file.getLastModificationTime();
    if (file == loadedFile && modified == loadedModifiedTime && getPageCount() > 0) {
        setPage(initialPage);
        return;
    }

    clear();
    if (!file.existsAsFile()) {
        statusText = "Chart missing. Use Find PDF to locate " + file.getFileName() + ".";
    } else if (auto* document = openDocument(file); isReadable(document)) {
        view.document = document;
        loadedFile = file;
        loadedModifiedTime = modified;
        nativeView.setVisible(true);
        fitPage();
        setPage(initialPage);
    } else {
        statusText = "This PDF could not be opened. Choose an unlocked PDF chart.";
    }
    repaint();
}

void PdfChartViewer::clear() {
    juce::ScopedValueSetter<bool> updatingPage(loadingPage, true);
    ((PDFView*)nativeView.getView()).document = nil;
    nativeView.setVisible(false);
    loadedFile = juce::File{};
    loadedModifiedTime = juce::Time{};
    statusText.clear();
    repaint();
}

int PdfChartViewer::getPageCount() const {
    return (int)((PDFView*)nativeView.getView()).document.pageCount;
}

int PdfChartViewer::getCurrentPage() const {
    auto* view = (PDFView*)nativeView.getView();
    return view.currentPage == nil ? 0 : (int)[view.document indexForPage:view.currentPage];
}

void PdfChartViewer::setPage(int page) {
    auto* view = (PDFView*)nativeView.getView();
    if (const int count = getPageCount(); count > 0)
        [view goToPage:[view.document pageAtIndex:(NSUInteger)juce::jlimit(0, count - 1, page)]];
}

void PdfChartViewer::nextPage() { setPage(getCurrentPage() + 1); }
void PdfChartViewer::prevPage() { setPage(getCurrentPage() - 1); }

void PdfChartViewer::zoomBy(float factor) {
    if (getPageCount() == 0)
        return;
    auto* view = (PDFView*)nativeView.getView();
    const auto scale = view.scaleFactor;
    view.autoScales = NO;
    view.scaleFactor = juce::jlimit(view.minScaleFactor, view.maxScaleFactor, scale * factor);
}

void PdfChartViewer::fitPage() {
    ((PDFView*)nativeView.getView()).autoScales = YES;
}

void PdfChartViewer::setNightMode(bool enabled) {
    if (nightMode == enabled)
        return;
    nightMode = enabled;
    auto* view = (PDFView*)nativeView.getView();
    view.wantsLayer = YES;
    if (nightMode) {
        if (auto* invert = [CIFilter filterWithName:@"CIColorInvert"])
            view.contentFilters = @[ invert ];
    } else {
        view.contentFilters = @[];
    }
}

void PdfChartViewer::paint(juce::Graphics& g) {
    g.fillAll(ThemeManager::get(Theme::Role::sunken));
    if (getPageCount() == 0) {
        g.setColour(ThemeManager::get(Theme::Role::textDim));
        g.setFont(juce::FontOptions(15.0f));
        g.drawFittedText(statusText, getLocalBounds().reduced(20),
                         juce::Justification::centred, 3);
    }
}

void PdfChartViewer::resized() {
    nativeView.setBounds(getLocalBounds());
}
#endif
