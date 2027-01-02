#include "FileLibrary.h"

#include <algorithm>

#include "BundledSamples.h"
#include "UiComponents.h"

#if JUCE_ANDROID
 #include <jni.h>
 #include <juce_core/native/juce_JNIHelpers_android.h>
#endif

namespace {
    bool canWriteDirectory(const juce::File& dir) {
        if (! dir.createDirectory())
            return false;

        const auto probe = dir.getChildFile(".drumkick_write_test");

        if (! probe.replaceWithText("ok"))
            return false;

        probe.deleteFile();
        return true;
    }

    void copyTextIfMissing(const juce::File& target, const char* content) {
        if (target.existsAsFile())
            return;

        target.replaceWithText(juce::String::fromUTF8(content));
    }

   #if JUCE_ANDROID
    juce::String findChildUri(const juce::AndroidDocument& parent, const juce::String& name) {
        auto* env = juce::getEnv();

        if (env == nullptr)
            return {};

        auto* cls = env->FindClass("com/drumkick/app/DocumentTree");

        if (cls == nullptr) {
            env->ExceptionClear();
            return {};
        }

        const auto method = env->GetStaticMethodID(
            cls, "findChild",
            "(Landroid/content/Context;Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;");

        if (method == nullptr) {
            env->ExceptionClear();
            env->DeleteLocalRef(cls);
            return {};
        }

        auto context = juce::getAppContext();
        auto parentUrl = juce::javaString(parent.getUrl().toString(true));
        auto childName = juce::javaString(name);
        auto* result = static_cast<jstring>(env->CallStaticObjectMethod(
            cls, method, context.get(), parentUrl.get(), childName.get()));
        juce::String uri;

        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            result = nullptr;
        }

        if (result != nullptr) {
            uri = juce::juceString(env, result);
            env->DeleteLocalRef(result);
        }

        env->DeleteLocalRef(cls);
        return uri;
    }

    bool writeTextToUri(const juce::String& uriString, const juce::String& text) {
        auto* env = juce::getEnv();

        if (env == nullptr)
            return false;

        auto* cls = env->FindClass("com/drumkick/app/DocumentTree");

        if (cls == nullptr) {
            env->ExceptionClear();
            return false;
        }

        const auto method = env->GetStaticMethodID(
            cls, "writeText",
            "(Landroid/content/Context;Ljava/lang/String;Ljava/lang/String;)Z");

        if (method == nullptr) {
            env->ExceptionClear();
            env->DeleteLocalRef(cls);
            return false;
        }

        auto context = juce::getAppContext();
        auto uri = juce::javaString(uriString);
        auto content = juce::javaString(text);
        jboolean ok = env->CallStaticBooleanMethod(cls, method, context.get(), uri.get(),
                                                   content.get());

        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            ok = JNI_FALSE;
        }

        env->DeleteLocalRef(cls);
        return ok == JNI_TRUE;
    }

    juce::String callDocumentTreeStringWithContext(const char* methodName,
                                                   const char* signature,
                                                   const juce::String& arg1,
                                                   const juce::String& arg2) {
        auto* env = juce::getEnv();

        if (env == nullptr)
            return {};

        auto* cls = env->FindClass("com/drumkick/app/DocumentTree");

        if (cls == nullptr) {
            env->ExceptionClear();
            return {};
        }

        const auto method = env->GetStaticMethodID(cls, methodName, signature);

        if (method == nullptr) {
            env->ExceptionClear();
            env->DeleteLocalRef(cls);
            return {};
        }

        auto context = juce::getAppContext();
        auto a1 = juce::javaString(arg1);
        auto a2 = juce::javaString(arg2);
        auto* result = static_cast<jstring>(env->CallStaticObjectMethod(
            cls, method, context.get(), a1.get(), a2.get()));
        juce::String out;

        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            result = nullptr;
        }

        if (result != nullptr) {
            out = juce::juceString(env, result);
            env->DeleteLocalRef(result);
        }

        env->DeleteLocalRef(cls);
        return out;
    }

    juce::String documentsFolderUri(const juce::String& relativePath) {
        auto* env = juce::getEnv();

        if (env == nullptr)
            return {};

        auto* cls = env->FindClass("com/drumkick/app/DocumentTree");

        if (cls == nullptr) {
            env->ExceptionClear();
            return {};
        }

        const auto method = env->GetStaticMethodID(
            cls, "documentsFolderUri", "(Ljava/lang/String;)Ljava/lang/String;");

        if (method == nullptr) {
            env->ExceptionClear();
            env->DeleteLocalRef(cls);
            return {};
        }

        auto path = juce::javaString(relativePath);
        auto* result = static_cast<jstring>(env->CallStaticObjectMethod(cls, method, path.get()));
        juce::String out;

        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            result = nullptr;
        }

        if (result != nullptr) {
            out = juce::juceString(env, result);
            env->DeleteLocalRef(result);
        }

        env->DeleteLocalRef(cls);
        return out;
    }

    juce::String resultUriFromIntent(jobject intent) {
        auto* env = juce::getEnv();

        if (env == nullptr || intent == nullptr)
            return {};

        auto* cls = env->FindClass("com/drumkick/app/DocumentTree");

        if (cls == nullptr) {
            env->ExceptionClear();
            return {};
        }

        const auto method = env->GetStaticMethodID(
            cls, "resultUri", "(Landroid/content/Intent;)Ljava/lang/String;");

        if (method == nullptr) {
            env->ExceptionClear();
            env->DeleteLocalRef(cls);
            return {};
        }

        auto* result = static_cast<jstring>(
            env->CallStaticObjectMethod(cls, method, intent));
        juce::String out;

        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            result = nullptr;
        }

        if (result != nullptr) {
            out = juce::juceString(env, result);
            env->DeleteLocalRef(result);
        }

        env->DeleteLocalRef(cls);
        return out;
    }

    juce::String subfolderUri(const juce::String& treeReference, const juce::String& subfolder) {
        if (treeReference.isEmpty())
            return {};

        return callDocumentTreeStringWithContext(
            "subfolderUri",
            "(Landroid/content/Context;Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;",
            treeReference, subfolder);
    }

    void launchAndroidPicker(const juce::String& action, const juce::String& mimeType,
                             const juce::String& initialUri, const juce::String& title,
                             bool openableCategory, std::function<void(const juce::URL&)> callback) {
        auto* env = juce::getEnv();

        if (env == nullptr) {
            callback({});
            return;
        }

        auto intent = juce::LocalRef<jobject>(env->NewObject(
            juce::AndroidIntent, juce::AndroidIntent.constructWithString,
            juce::javaString(action).get()));

        if (intent == nullptr) {
            callback({});
            return;
        }

        if (mimeType.isNotEmpty()) {
            env->CallObjectMethod(intent.get(), juce::AndroidIntent.setType,
                                  juce::javaString(mimeType).get());
        }

        if (initialUri.isNotEmpty()) {
            auto uri = juce::LocalRef<jobject>(env->CallStaticObjectMethod(
                juce::AndroidUri, juce::AndroidUri.parse, juce::javaString(initialUri).get()));
            env->CallObjectMethod(intent.get(), juce::AndroidIntent.putExtraParcelable,
                                  juce::javaString("android.provider.extra.INITIAL_URI").get(),
                                  uri.get());
        }

        if (title.isNotEmpty()) {
            env->CallObjectMethod(intent.get(), juce::AndroidIntent.putExtraString,
                                  juce::javaString("android.intent.extra.TITLE").get(),
                                  juce::javaString(title).get());
        }

        if (openableCategory) {
            env->CallObjectMethod(intent.get(), juce::AndroidIntent.addCategory,
                                  juce::javaString("android.intent.category.OPENABLE").get());
        }

        juce::startAndroidActivityForResult(
            intent, 7001,
            [callback](int, int resultCode, juce::LocalRef<jobject> data) {
                if (resultCode != -1 || data == nullptr) {
                    callback({});
                    return;
                }

                const auto uri = resultUriFromIntent(data.get());
                callback(uri.isEmpty() ? juce::URL() : juce::URL(uri));
            });
    }

    std::vector<juce::String> listChildrenNames(const juce::String& parentUri,
                                                const juce::String& suffix) {
        std::vector<juce::String> names;
        auto* env = juce::getEnv();

        if (env == nullptr || parentUri.isEmpty())
            return names;

        auto* cls = env->FindClass("com/drumkick/app/DocumentTree");

        if (cls == nullptr) {
            env->ExceptionClear();
            return names;
        }

        const auto method = env->GetStaticMethodID(
            cls, "listChildren",
            "(Landroid/content/Context;Ljava/lang/String;Ljava/lang/String;)[Ljava/lang/String;");

        if (method == nullptr) {
            env->ExceptionClear();
            env->DeleteLocalRef(cls);
            return names;
        }

        auto context = juce::getAppContext();
        auto uri = juce::javaString(parentUri);
        auto ext = juce::javaString(suffix);
        auto* array = static_cast<jobjectArray>(env->CallStaticObjectMethod(
            cls, method, context.get(), uri.get(), ext.get()));

        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            array = nullptr;
        }

        if (array != nullptr) {
            const auto count = env->GetArrayLength(array);

            for (jsize i = 0; i < count; ++i) {
                auto element = juce::LocalRef<jstring>(
                    static_cast<jstring>(env->GetObjectArrayElement(array, i)));

                if (element != nullptr)
                    names.push_back(juce::juceString(env, element.get()));
            }

            env->DeleteLocalRef(array);
        }

        env->DeleteLocalRef(cls);
        return names;
    }

    std::unique_ptr<LibraryFileDialog> activeLibraryFileDialog;

    juce::AndroidDocument findChildByName(const juce::AndroidDocument& parent,
                                         const juce::String& name) {
        const auto uri = findChildUri(parent, name);

        if (uri.isEmpty())
            return {};

        return juce::AndroidDocument::fromDocument(juce::URL(uri));
    }

    juce::AndroidDocument getOrCreateChildDirectory(const juce::AndroidDocument& parent,
                                                   const juce::String& name) {
        auto existing = findChildByName(parent, name);

        if (existing.hasValue())
            return existing;

        return parent.createChildDirectory(name);
    }

    void copyAndroidTextIfMissing(const juce::AndroidDocument& parent, const char* fileName,
                                  const char* content) {
        if (findChildByName(parent, fileName).hasValue())
            return;

        auto doc = parent.createChildDocumentWithTypeAndName("application/json", fileName);

        if (! doc.hasValue())
            return;

        writeTextToUri(doc.getUrl().toString(true), juce::String::fromUTF8(content));
    }

    juce::AndroidDocument documentForReference(const juce::String& reference) {
        const juce::URL url(reference);
        auto doc = juce::AndroidDocument::fromDocument(url);

        if (! doc.hasValue() && url.isLocalFile())
            doc = juce::AndroidDocument::fromFile(url.getLocalFile());

        return doc;
    }
   #endif
}

juce::File drumkick::documentsDirectory() {
    auto docs = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory);

    if (docs == juce::File())
        docs = juce::File::getSpecialLocation(juce::File::userHomeDirectory).getChildFile("Documents");

    return docs;
}

juce::File drumkick::defaultLibraryDirectory() {
    return documentsDirectory().getChildFile("DrumKit");
}

juce::String drumkick::storedLibraryReference(const SettingsStore& settings) {
   #if JUCE_ANDROID
    return settings.getValue("libraryTreeUri", "");
   #else
    return settings.getValue("libraryDirectory", "");
   #endif
}

juce::String drumkick::storedLibraryDisplayName(const SettingsStore& settings) {
   #if JUCE_ANDROID
    return settings.getValue("libraryTreeName", "");
   #else
    const auto ref = storedLibraryReference(settings);
    return ref.isNotEmpty() ? ref : juce::String();
   #endif
}

bool drumkick::hasStoredLibrary(const SettingsStore& settings) {
    return storedLibraryReference(settings).isNotEmpty();
}

bool drumkick::prepareLibraryReference(const juce::String& reference, bool copySamples,
                                       juce::String* displayNameOut) {
   #if JUCE_ANDROID
    if (reference.isEmpty())
        return false;

    const juce::URL url(reference);
    auto root = juce::AndroidDocument::fromTree(url);

    if (! root.hasValue())
        return false;

    const auto rootInfo = root.getInfo();

    if (! rootInfo.exists() || ! rootInfo.isDirectory() || ! rootInfo.canWrite())
        return false;

    const auto sessions = getOrCreateChildDirectory(root, "Sessions");
    const auto patterns = getOrCreateChildDirectory(root, "Patterns");
    const auto kits = getOrCreateChildDirectory(root, "Kits");

    if (! sessions.hasValue() || ! patterns.hasValue() || ! kits.hasValue())
        return false;

    if (! sessions.getInfo().canWrite() || ! patterns.getInfo().canWrite()
        || ! kits.getInfo().canWrite())
        return false;

    if (copySamples) {
        copyAndroidTextIfMissing(sessions, drumkick::samples::sessionFileName,
                                 drumkick::samples::sessionContent);
        copyAndroidTextIfMissing(patterns, drumkick::samples::patternFileName,
                                 drumkick::samples::patternContent);
    }

    if (displayNameOut != nullptr)
        *displayNameOut = rootInfo.getName();

    return true;
   #else
    if (reference.isEmpty())
        return false;

    const juce::File root(reference);

    if (! canWriteDirectory(root))
        return false;

    const juce::File sessions = root.getChildFile("Sessions");
    const juce::File patterns = root.getChildFile("Patterns");
    const juce::File kits = root.getChildFile("Kits");

    if (! canWriteDirectory(sessions) || ! canWriteDirectory(patterns)
        || ! canWriteDirectory(kits))
        return false;

    if (copySamples) {
        copyTextIfMissing(sessions.getChildFile(drumkick::samples::sessionFileName),
                          drumkick::samples::sessionContent);
        copyTextIfMissing(patterns.getChildFile(drumkick::samples::patternFileName),
                          drumkick::samples::patternContent);
    }

    if (displayNameOut != nullptr)
        *displayNameOut = root.getFullPathName();

    return true;
   #endif
}

bool drumkick::prepareStoredLibrary(const SettingsStore& settings, bool copySamples) {
    return prepareLibraryReference(storedLibraryReference(settings), copySamples);
}

void drumkick::releaseLibraryReference(const juce::String& reference) {
   #if JUCE_ANDROID
    if (reference.contains("content://"))
        juce::AndroidDocumentPermission::releasePersistentReadWriteAccess(juce::URL(reference));
   #else
    juce::ignoreUnused(reference);
   #endif
}

void drumkick::storeLibraryReference(SettingsStore& settings, const juce::String& reference,
                                     const juce::String& displayName) {
    const auto oldReference = storedLibraryReference(settings);

    if (oldReference.isNotEmpty() && oldReference != reference)
        releaseLibraryReference(oldReference);

   #if JUCE_ANDROID
    settings.setValue("libraryTreeUri", reference);
    settings.setValue("libraryTreeName", displayName);
    settings.removeValue("libraryDirectory");
   #else
    settings.setValue("libraryDirectory", reference);
   #endif

    settings.removeValue("sessionDirectory");
    settings.removeValue("patternDirectory");
    settings.removeValue("kitDirectory");
    settings.saveIfNeeded();
}

void drumkick::clearStoredLibrary(SettingsStore& settings) {
    const auto oldReference = storedLibraryReference(settings);

    if (oldReference.isNotEmpty())
        releaseLibraryReference(oldReference);

   #if JUCE_ANDROID
    settings.removeValue("libraryTreeUri");
    settings.removeValue("libraryTreeName");
    settings.removeValue("libraryDirectory");
   #else
    settings.removeValue("libraryDirectory");
   #endif

    settings.saveIfNeeded();
}

void drumkick::chooseLibraryFolder(const SettingsStore& settings, juce::Component* parent,
                                   std::unique_ptr<juce::FileChooser>& chooserSlot,
                                   std::function<void(const juce::String& reference)> callback) {
   #if JUCE_ANDROID
    juce::ignoreUnused(settings, parent, chooserSlot);
    const auto initial = documentsFolderUri("DrumKit");
    launchAndroidPicker(
        "android.intent.action.OPEN_DOCUMENT_TREE", {}, initial, {}, false,
        [callback](const juce::URL& url) {
            if (url == juce::URL()) {
                callback({});
                return;
            }

            juce::AndroidDocumentPermission::takePersistentReadWriteAccess(url);
            callback(url.toString(true));
        });
   #else
    const auto savedRef = storedLibraryReference(settings);
    auto start = savedRef.isNotEmpty() ? juce::File(savedRef) : defaultLibraryDirectory();

    if (! start.isDirectory()) {
        const auto parentDir = start.getParentDirectory();
        start = parentDir.isDirectory() ? parentDir : documentsDirectory();
    }

    chooserSlot = std::make_unique<juce::FileChooser>(
        "Choose DrumKick files folder", start, "", true, false, parent);
    chooserSlot->launchAsync(
        juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
        [callback](const juce::FileChooser& chooser) {
            const auto dir = chooser.getResult();
            callback(dir == juce::File() ? juce::String() : dir.getFullPathName());
        });
   #endif
}

void drumkick::chooseLibraryFile(const SettingsStore& settings, const juce::String& subfolder,
                                 bool saveMode, const juce::String& suggestedName,
                                 const juce::String& expectedExtension, juce::Component* parent,
                                 std::unique_ptr<juce::FileChooser>& chooserSlot,
                                 std::function<void(LibraryFile)> callback) {
   #if JUCE_ANDROID
    juce::ignoreUnused(chooserSlot);

    auto files = listLibraryFiles(settings, subfolder, expectedExtension);
    auto launchOther = [settings, subfolder, saveMode, suggestedName, expectedExtension, callback]() {
        auto initial = subfolderUri(storedLibraryReference(settings), subfolder);

        if (initial.isEmpty())
            initial = documentsFolderUri("DrumKit/" + subfolder);

        const auto action = saveMode ? juce::String("android.intent.action.CREATE_DOCUMENT")
                                     : juce::String("android.intent.action.OPEN_DOCUMENT");
        const auto mime = saveMode ? juce::String("application/json") : juce::String("*/*");
        launchAndroidPicker(
            action, mime, initial, saveMode ? suggestedName : juce::String(), true,
            [callback, expectedExtension](const juce::URL& url) {
                if (url == juce::URL()) {
                    callback({});
                    return;
                }

                juce::AndroidDocumentPermission::takePersistentReadWriteAccess(url);
                auto doc = documentForReference(url.toString(true));

                if (! doc.hasValue()) {
                    callback({});
                    return;
                }

                auto name = doc.getInfo().getName();

                if (expectedExtension.isNotEmpty() && ! name.endsWithIgnoreCase(expectedExtension)) {
                    if (doc.renameTo(name + expectedExtension)) {
                        name = doc.getInfo().getName();
                        juce::AndroidDocumentPermission::takePersistentReadWriteAccess(doc.getUrl());
                    }
                }

                callback({ name, doc.getUrl().toString(true) });
            });
    };

    if (parent == nullptr) {
        callback({});
        return;
    }

    auto cleanup = [] {
        juce::MessageManager::callAsync([] {
            activeLibraryFileDialog.reset();
        });
    };

    auto dialog = std::make_unique<LibraryFileDialog>(
        saveMode ? juce::String("Save File") : juce::String("Open File"), files, saveMode,
        [settings, subfolder, expectedExtension, saveMode, callback, cleanup](
            const juce::String& rawName) {
            auto name = rawName;

            if (expectedExtension.isNotEmpty() && ! name.endsWithIgnoreCase(expectedExtension))
                name += expectedExtension;

            callback(libraryFileInSubfolder(settings, subfolder, name, saveMode));
            cleanup();
        },
        [launchOther, cleanup] {
            launchOther();
            cleanup();
        },
        cleanup);

    if (saveMode && suggestedName.isNotEmpty())
        dialog->setInitialName(suggestedName);

    activeLibraryFileDialog = std::move(dialog);
    parent->addAndMakeVisible(*activeLibraryFileDialog);
    activeLibraryFileDialog->open(*parent);
   #else
    const auto rootRef = storedLibraryReference(settings);
    const auto base = rootRef.isNotEmpty() ? juce::File(rootRef) : defaultLibraryDirectory();
    auto start = base.getChildFile(subfolder);
    start.createDirectory();

    if (saveMode && suggestedName.isNotEmpty())
        start = start.getChildFile(suggestedName);

    const auto filter = expectedExtension.isEmpty() ? juce::String("*")
                                                   : juce::String("*") + expectedExtension;
    const auto flags = saveMode
        ? (juce::FileBrowserComponent::saveMode
           | juce::FileBrowserComponent::canSelectFiles
           | juce::FileBrowserComponent::warnAboutOverwriting)
        : (juce::FileBrowserComponent::openMode
           | juce::FileBrowserComponent::canSelectFiles);
    chooserSlot = std::make_unique<juce::FileChooser>(
        saveMode ? "Save file" : "Load file", start, filter, true, false, parent);
    chooserSlot->launchAsync(
        flags, [callback, expectedExtension](const juce::FileChooser& chooser) {
            auto file = chooser.getResult();

            if (file == juce::File()) {
                callback({});
                return;
            }

            if (expectedExtension.isNotEmpty() && file.getFileExtension().isEmpty())
                file = file.withFileExtension(expectedExtension);

            callback({ file.getFileName(), file.getFullPathName() });
        });
   #endif
}

std::vector<juce::String> drumkick::listLibraryFiles(const SettingsStore& settings,
                                                    const juce::String& subfolder,
                                                    const juce::String& extension) {
   #if JUCE_ANDROID
    const auto parentUri = subfolderUri(storedLibraryReference(settings), subfolder);
    return listChildrenNames(parentUri, extension);
   #else
    const auto rootRef = storedLibraryReference(settings);
    const auto base = rootRef.isNotEmpty() ? juce::File(rootRef) : defaultLibraryDirectory();
    const auto dir = base.getChildFile(subfolder);
    std::vector<juce::String> names;
    juce::Array<juce::File> found;
    const auto pattern = extension.isEmpty() ? juce::String("*")
                                             : juce::String("*") + extension;
    dir.findChildFiles(found, juce::File::findFiles, false, pattern);

    for (const auto& file : found)
        names.push_back(file.getFileName());

    std::sort(names.begin(), names.end(), [](const juce::String& a, const juce::String& b) {
        return a.compareIgnoreCase(b) < 0;
    });
    return names;
   #endif
}

drumkick::LibraryFile drumkick::libraryFileInSubfolder(const SettingsStore& settings,
                                                       const juce::String& subfolder,
                                                       const juce::String& fileName,
                                                       bool createIfMissing) {
   #if JUCE_ANDROID
    const auto parentUri = subfolderUri(storedLibraryReference(settings), subfolder);

    if (parentUri.isEmpty())
        return {};

    auto parent = juce::AndroidDocument::fromDocument(juce::URL(parentUri));

    if (! parent.hasValue())
        return {};

    auto existing = findChildByName(parent, fileName);

    if (existing.hasValue())
        return { existing.getInfo().getName(), existing.getUrl().toString(true) };

    if (! createIfMissing)
        return {};

    auto created = parent.createChildDocumentWithTypeAndName("application/json", fileName);

    if (! created.hasValue())
        return {};

    return { created.getInfo().getName(), created.getUrl().toString(true) };
   #else
    const auto rootRef = storedLibraryReference(settings);
    const auto base = rootRef.isNotEmpty() ? juce::File(rootRef) : defaultLibraryDirectory();
    const auto dir = base.getChildFile(subfolder);
    dir.createDirectory();
    const auto file = dir.getChildFile(fileName);

    if (! createIfMissing && ! file.existsAsFile())
        return {};

    return { file.getFileName(), file.getFullPathName() };
   #endif
}

drumkick::LibraryFile drumkick::libraryFileFromReference(const juce::String& reference) {
    if (reference.isEmpty())
        return {};

   #if JUCE_ANDROID
    auto doc = documentForReference(reference);

    if (! doc.hasValue())
        return {};

    return { doc.getInfo().getName(), doc.getUrl().toString(true) };
   #else
    const juce::File file(reference);
    return { file.getFileName(), file.getFullPathName() };
   #endif
}

bool drumkick::libraryFileExists(const LibraryFile& file) {
    if (! file.isValid())
        return false;

   #if JUCE_ANDROID
    auto doc = documentForReference(file.reference);

    if (! doc.hasValue())
        return false;

    const auto info = doc.getInfo();
    return info.exists() && ! info.isDirectory();
   #else
    return juce::File(file.reference).existsAsFile();
   #endif
}

bool drumkick::readLibraryFile(const LibraryFile& file, juce::String& textOut) {
    if (! file.isValid())
        return false;

   #if JUCE_ANDROID
    auto doc = documentForReference(file.reference);

    if (! doc.hasValue())
        return false;

    auto stream = doc.createInputStream();

    if (stream == nullptr)
        return false;

    textOut = stream->readEntireStreamAsString();
    return true;
   #else
    const juce::File f(file.reference);

    if (! f.existsAsFile())
        return false;

    textOut = f.loadFileAsString();
    return true;
   #endif
}

bool drumkick::writeLibraryFile(const LibraryFile& file, const juce::String& text) {
    if (! file.isValid())
        return false;

   #if JUCE_ANDROID
    return writeTextToUri(file.reference, text);
   #else
    return juce::File(file.reference).replaceWithText(text);
   #endif
}
