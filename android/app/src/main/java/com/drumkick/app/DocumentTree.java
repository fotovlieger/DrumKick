package com.drumkick.app;

import android.content.ClipData;
import android.content.Context;
import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.os.Environment;
import android.provider.DocumentsContract;

import java.io.File;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Collections;
import java.util.List;

public final class DocumentTree
{
    private DocumentTree()
    {
    }

    public static boolean writeText (Context context, String uriString, String text)
    {
        if (context == null || uriString == null || text == null)
            return false;

        try (OutputStream stream = context.getContentResolver()
                                            .openOutputStream (Uri.parse (uriString), "wt"))
        {
            if (stream == null)
                return false;

            stream.write (text.getBytes (StandardCharsets.UTF_8));
            stream.flush();
            return true;
        }
        catch (Exception ignored)
        {
            return false;
        }
    }

    public static String resultUri (Intent intent)
    {
        if (intent == null)
            return null;

        try
        {
            final ClipData clipData = intent.getClipData();

            if (clipData != null && clipData.getItemCount() > 0)
            {
                final Uri uri = clipData.getItemAt (0).getUri();

                if (uri != null)
                    return uri.toString();
            }

            final Uri data = intent.getData();
            return data != null ? data.toString() : null;
        }
        catch (Exception ignored)
        {
            return null;
        }
    }

    public static String documentsFolderUri (String relativePath)
    {
        try
        {
            final File storageRoot = Environment.getExternalStorageDirectory();
            final File documents = Environment.getExternalStoragePublicDirectory (
                                       Environment.DIRECTORY_DOCUMENTS);
            final String rootPath = storageRoot.getCanonicalPath();
            final String documentsPath = documents.getCanonicalPath();
            String relative = documents.getName();

            if (documentsPath.equals (rootPath))
                relative = "";
            else if (documentsPath.startsWith (rootPath + File.separator))
                relative = documentsPath.substring (rootPath.length() + 1);

            final StringBuilder documentId = new StringBuilder ("primary:").append (relative);

            if (relativePath != null && ! relativePath.isEmpty())
            {
                if (documentId.length() > 0 && documentId.charAt (documentId.length() - 1) != '/')
                    documentId.append ('/');

                documentId.append (relativePath);
            }

            return DocumentsContract.buildDocumentUri ("com.android.externalstorage.documents",
                                                       documentId.toString()).toString();
        }
        catch (Exception ignored)
        {
            return null;
        }
    }

    public static String subfolderUri (Context context, String treeUriString, String displayName)
    {
        if (context == null || treeUriString == null || treeUriString.isEmpty())
            return null;

        try
        {
            final Uri treeUri = Uri.parse (treeUriString);
            final String rootId = DocumentsContract.getTreeDocumentId (treeUri);
            final Uri rootUri = DocumentsContract.buildDocumentUriUsingTree (treeUri, rootId);

            if (displayName == null || displayName.isEmpty())
                return rootUri.toString();

            final String child = findChild (context, rootUri.toString(), displayName);
            return child != null ? child : rootUri.toString();
        }
        catch (Exception ignored)
        {
            return null;
        }
    }

    public static String[] listChildren (Context context, String parentUriString, String suffix)
    {
        final List<String> names = new ArrayList<>();

        if (context == null || parentUriString == null)
            return new String[0];

        try
        {
            final Uri parentUri = Uri.parse (parentUriString);
            final String parentId = DocumentsContract.getDocumentId (parentUri);
            final Uri childrenUri = DocumentsContract.buildChildDocumentsUriUsingTree (parentUri, parentId);
            final String[] columns = {
                DocumentsContract.Document.COLUMN_DISPLAY_NAME,
                DocumentsContract.Document.COLUMN_MIME_TYPE
            };

            try (Cursor cursor = context.getContentResolver().query (childrenUri, columns,
                                                                     null, null, null))
            {
                if (cursor != null)
                {
                    while (cursor.moveToNext())
                    {
                        final String name = cursor.getString (0);
                        final String mime = cursor.getString (1);

                        if (name == null || DocumentsContract.Document.MIME_TYPE_DIR.equals (mime))
                            continue;

                        if (suffix == null || suffix.isEmpty() || name.endsWith (suffix))
                            names.add (name);
                    }
                }
            }
        }
        catch (Exception ignored)
        {
        }

        Collections.sort (names, String.CASE_INSENSITIVE_ORDER);
        return names.toArray (new String[0]);
    }

    public static String findChild (Context context, String parentUriString, String displayName)
    {
        if (context == null || parentUriString == null || displayName == null)
            return null;

        try
        {
            final Uri parentUri = Uri.parse (parentUriString);
            final String parentId = DocumentsContract.getDocumentId (parentUri);
            final Uri childrenUri = DocumentsContract.buildChildDocumentsUriUsingTree (parentUri, parentId);
            final String[] columns = {
                DocumentsContract.Document.COLUMN_DOCUMENT_ID,
                DocumentsContract.Document.COLUMN_DISPLAY_NAME
            };

            try (Cursor cursor = context.getContentResolver().query (childrenUri, columns,
                                                                     null, null, null))
            {
                if (cursor != null)
                {
                    while (cursor.moveToNext())
                    {
                        final String id = cursor.getString (0);
                        final String name = cursor.getString (1);

                        if (displayName.equals (name))
                            return DocumentsContract.buildDocumentUriUsingTree (parentUri, id).toString();
                    }
                }
            }
        }
        catch (Exception ignored)
        {
        }

        return null;
    }
}
