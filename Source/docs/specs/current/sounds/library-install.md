# Sound Library catalog, files and install records

[Current internal contracts](../README.md) · Observed on `ba11528`

What it means for a downloadable sound to be listed, cached, installed and available to play.

## Owners and callers

`SoundLibraryCatalog` provides entries. `SoundLibraryDownloadManager` runs transfers and extraction. `SoundLibraryStore` provides the installed layout, shared banks and install records. The Sounds browser can then resolve the patch to a local sample file.

## Observed contract

- A transfer can reuse a cached archive or stage a job’s `.part` file. The archive cache is keyed by source URL. Download validation uses the supplied SHA-256, or MD5 when SHA-256 is absent and MD5 is supplied. The library root setting redirects storage, with separate historical locations when the setting is empty. [Transfer and cache lookup](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/SoundLibrary/SoundLibraryDownloader.cpp#L313) · [Checksum checks](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/SoundLibrary/SoundLibraryDownloader.cpp#L371) · [Cache identity](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/SoundLibrary/SoundLibraryDownloader.cpp#L871) · [Storage root](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/SoundLibrary/SoundLibraryPaths.h#L19)
- Extraction and placement depend on the library format. Multiple catalog entries can share one installed bank. The store coordinates bank placement and protects shared or pending references. The downloader can register sibling entries from the same archive or bank. PKCubed FLAC-streaming piano banks (`format: "pkcubed"`, magic `BNK4`/`BNK5`) validate magic bytes and install to `Library/pkcubed/<media_title>` so `Grand73Processor::locatePkCubedBank` discovers them directly. [Format-dependent placement](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/SoundLibrary/SoundLibraryDownloader.cpp#L558) · [Shared bank placement](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/SoundLibrary/SoundLibraryStore.cpp#L313) · [Shared references](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/SoundLibrary/SoundLibraryStore.cpp#L400) · [Sibling registration](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/SoundLibrary/SoundLibraryDownloader.cpp#L623)
- Successful placement and durable registration are distinct. The downloader can report that a patch was stored but its record failed. The store tries metadata output and mutates the in-memory record before it reports a manifest-write failure, so the UI, disk and a fresh launch can disagree after a partial failure. [Install result](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/SoundLibrary/SoundLibraryDownloader.cpp#L616) · [Record and manifest](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/SoundLibrary/SoundLibraryStore.cpp#L348)

## When changing this area

Keep catalog identity, archive identity and installed bank references distinct. Reuse the store for path and registry updates. When changing retry or uninstall, follow all consumer records to the shared file and verify what can be discovered after restarting.

## Verification

Add to the existing library self-tests with a disposable storage root and local payloads. Include checksum rejection, interruption and retry, a manifest write failure after placement, and removing one of two installed entries pointing to the same bank. Check bytes, registry and browser visibility after restart.

## Related contracts

[Instrument selection](../sounds/instrument-selection.md) · [Application data](../platform/application-data.md) · [Generated assets](../platform/generated-assets.md)
