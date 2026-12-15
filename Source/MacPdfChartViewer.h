#pragma once

#include <JuceHeader.h>

#if JUCE_MAC
class PdfChartViewer final : public juce::Component {
public:
    PdfChartViewer();
    ~PdfChartViewer() override;

    std::function<void(int, int)> onPageChanged;

    void loadPdf(const juce::File& file, int initialPage = 0);
    void clear();
    void nextPage();
    void prevPage();
    void zoomBy(float factor);
    void fitPage();

    int getCurrentPage() const;
    int getPageCount() const;
    static bool canOpen(const juce::File& file);

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    void setPage(int page);

    juce::NSViewComponent nativeView;
    void* pageObserver = nullptr;
    juce::File loadedFile;
    juce::Time loadedModifiedTime;
    juce::String statusText;
    bool loadingPage = false;
};
#endif
