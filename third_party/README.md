# third_party

## WebView2 SDK

This project requires the **Microsoft.Web.WebView2** NuGet package.

### Option A — NuGet CLI (recommended)

```bat
nuget install Microsoft.Web.WebView2 -OutputDirectory third_party
```

Then rename the versioned folder:

```bat
ren third_party\Microsoft.Web.WebView2.1.x.xxxx third_party\Microsoft.Web.WebView2
```

### Option B — Manual download

1. Go to: https://www.nuget.org/packages/Microsoft.Web.WebView2
2. Click "Download package" — you get a `.nupkg` file (it is a ZIP).
3. Extract it so the layout is:

```
third_party/
└─ Microsoft.Web.WebView2/
   └─ build/
      └─ native/
         ├─ include/
         │  ├─ WebView2.h
         │  └─ WebView2EnvironmentOptions.h
         └─ x64/
            ├─ WebView2LoaderStatic.lib   ← preferred
            └─ WebView2Loader.dll         ← needed at runtime if using dynamic loader
```

### Option C — cmake cache variable

If you have the SDK elsewhere, pass its root path when configuring:

```bat
cmake --preset windows-msvc-x64 -DWEBVIEW2_SDK_ROOT=C:\path\to\Microsoft.Web.WebView2
```
