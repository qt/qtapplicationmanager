// Copyright (C) 2021 The Qt Company Ltd.
// Copyright (C) 2019 Luxoft Sweden AB
// Copyright (C) 2018 Pelagicore AG
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR GPL-3.0-only
// Qt-Security score:critical reason:data-parser

#include <optional>
#include <cerrno>

#include <QStringList>
#include <QThread>
#include <QAtomicInt>
#include <QFile>
#include <QDir>
#include <QDataStream>
#include <QUrl>
#include <QDebug>
#include <QCryptographicHash>

#include <archive.h>
#include <archive_entry.h>

#include "packageutilities_p.h"
#include "packageextractor.h"
#include "packageextractor_p.h"
#include "exception.h"
#include "error.h"
#include "installationreport.h"
#include "utilities.h"
#include "packageinfo.h"
#include "qtyaml.h"

// archive.h might #define this for Android
#ifdef open
#  undef open
#endif
// these are not defined on all platforms
#ifndef S_IREAD
#  define S_IREAD S_IRUSR
#endif
#ifndef S_IEXEC
#  define S_IEXEC S_IXUSR
#endif

#if defined(Q_OS_LINUX)
#  include <sys/xattr.h>
#endif


using namespace Qt::StringLiterals;

QT_BEGIN_NAMESPACE_AM

PackageExtractor::PackageExtractor(const QUrl &downloadUrl, const QDir &destinationDir, QObject *parent)
    : QObject(parent)
    , d(new PackageExtractorPrivate(this, downloadUrl))
{
    setDestinationDirectory(destinationDir);
}

QDir PackageExtractor::destinationDirectory() const
{
    return { d->m_destinationPath };
}

void PackageExtractor::setDestinationDirectory(const QDir &destinationDir)
{
    d->m_destinationPath = destinationDir.absolutePath() + u'/';
}

void PackageExtractor::setFileExtractedCallback(const std::function<void(const QString &)> &callback)
{
    d->m_fileExtractedCallback = callback;
}

void PackageExtractor::setExtendedAttributeCallback(const std::function<void(const QString &, QByteArrayView, QByteArrayView)> &callback)
{
    d->m_extendedAttributeCallback = callback;
}

const InstallationReport &PackageExtractor::installationReport() const
{
    return d->m_report;
}

bool PackageExtractor::extract()
{
    if (!wasCanceled()) {
        d->m_failed = false;

        d->download(d->m_url);

        QMetaObject::invokeMethod(d, "extract", Qt::QueuedConnection);
        d->m_loop.exec();

        delete d->m_reply;
        d->m_reply = nullptr;
    }
    return !wasCanceled() && !hasFailed();
}

bool PackageExtractor::hasFailed() const
{
    return d->m_failed || wasCanceled();
}

bool PackageExtractor::wasCanceled() const
{
    return d->m_canceled != 0;
}

Error PackageExtractor::errorCode() const
{
    return wasCanceled() ? Error::Canceled : (d->m_failed ? d->m_errorCode : Error::None);
}

QString PackageExtractor::errorString() const
{
    return wasCanceled() ? u"canceled"_s : (d->m_failed ? d->m_errorString : QString());
}

/*! \internal
  This function can be called from another thread while extract() is running
*/
void PackageExtractor::cancel()
{
    if (!d->m_canceled.fetchAndStoreOrdered(1)) {
        if (d->m_loop.isRunning())
            d->m_loop.wakeUp();
    }
}


/* * * * * * * * * * * * * * * * * * *
 *  vvv PackageExtractorPrivate vvv  *
 * * * * * * * * * * * * * * * * * * */

PackageExtractorPrivate::PackageExtractorPrivate(PackageExtractor *extractor, const QUrl &downloadUrl)
    : QObject(extractor)
    , q(extractor)
    , m_url(downloadUrl)
    , m_nam(new QNetworkAccessManager(this))
    , m_report(QString())
{
    m_buffer.resize(64 * 1024);
}

qint64 PackageExtractorPrivate::readTar(struct archive *ar, const void **archiveBuffer)
{
    forever {
        // the event loop is gone
        if (!m_loop.isRunning()) {
            archive_set_error(ar, -1, "no eventloop");
            return -1;
        }
        // we have been canceled
        if (q->wasCanceled()) {
            archive_set_error(ar, -1, "canceled");
            return -1;
        }
        qint64 bytesAvailable = m_reply->bytesAvailable();

        // there is something to read
        // (or this is a FIFO and we need this ugly hack - for testing only though!)
        if ((bytesAvailable > 0) || m_downloadingFromFIFO) {
            qint64 bytesRead = m_reply->read(m_buffer.data(), m_buffer.size());

            if (bytesRead < 0) {
                // another FIFO hack: if the writer dies, we will get an -1 return from read()
                if (m_downloadingFromFIFO && m_reply->atEnd()) {
                    return 0;
                } else {
                    archive_set_error(ar, -1, "could not read from tar archive");
                    return -1;
                }
            }

            m_bytesReadTotal += bytesRead;
            *archiveBuffer = m_buffer.constData();

            qint64 progress = m_downloadTotal ? (100 * m_bytesReadTotal / m_downloadTotal) : 0;
            if (progress != m_lastProgress) {
                emit q->progress(qreal(progress) / 100);
                m_lastProgress = progress;
            }

            return bytesRead;
        }

        // got an error while reading
        if (m_reply->error() != QNetworkReply::NoError) {
            archive_set_error(ar, -1, "%s", qPrintable(m_reply->errorString()));
            return -1;
        }

        // we're done
        if (m_reply->isFinished())
            return 0;

        m_loop.processEvents(QEventLoop::WaitForMoreEvents);
    }
}

// Only clean relative paths are accepted. Together with the extractor refusing symlink entries and
// all callers extracting into a freshly created directory, this guarantees that every component of
// an accepted path names a directory created by this very extraction: no symlink can redirect the
// path-based operations below.
static void checkEntryPath(const QString &entryPath) noexcept(false)
{
    const QList<QStringView> components = QStringView { entryPath }.split(u'/');

    if (entryPath.startsWith(u'/') || entryPath.contains(u'\\') || components.contains(QStringView(u"..")))
        throw Exception("invalid archive entry '%1': pointing outside of extraction directory").arg(entryPath);
    if (components.contains(QStringView()) || components.contains(QStringView(u".")))
        throw Exception("invalid archive entry '%1': empty or '.' path component").arg(entryPath);
}

void PackageExtractorPrivate::extract()
{
    struct archive *ar = nullptr;

    try {
        ar = archive_read_new();
        if (!ar)
            throw Exception("[libarchive] could not create a new archive object");
        if (archive_read_support_format_tar(ar) != ARCHIVE_OK)
            throw ArchiveException(ar, "could not enable TAR support");
// disabled for now -- see libarchive.pro
//        if (archive_read_support_filter_xz(ar) != ARCHIVE_OK)
//            throw ArchiveException(ar, "could not enable XZ support");
        if (archive_read_support_filter_gzip(ar) != ARCHIVE_OK)
            throw ArchiveException(ar, "could not enable GZIP support");
#if !defined(Q_OS_ANDROID)
        if (archive_read_set_options(ar, "hdrcharset=UTF-8") != ARCHIVE_OK)
            throw ArchiveException(ar, "could not set the HDRCHARSET option");
#endif

        auto dummyCallback = [](archive *, void *) { return ARCHIVE_OK; };
        auto readCallback = [](archive *arRead, void *user, const void **buffer)
        { return static_cast<__LA_SSIZE_T>(static_cast<PackageExtractorPrivate *>(user)->readTar(arRead, buffer)); };

        if (archive_read_open(ar, this, dummyCallback, readCallback, dummyCallback) != ARCHIVE_OK)
            throw ArchiveException(ar, "could not open archive");

        bool seenHeader = false;
        bool seenFooter = false;
        QByteArray header;
        QByteArray footer;

        // the header selects the digest algorithm, so this is created in processMetaData()
        std::optional<PackageDigest> digest;

        // Iterate over all entries in the archive
        for (bool finished = false; !finished; ) {
            archive_entry *entry = nullptr;
            QFile f;
            std::optional<QCryptographicHash> manifestDigest; // only instantiated for info.yaml

            // Try to read the next entry from the archive

            switch (archive_read_next_header(ar, &entry)) {
            case ARCHIVE_EOF:
                finished = true;
                continue;
            case ARCHIVE_OK:
                break;
            default:
                throw ArchiveException(ar, "could not read header");
            }

            // Make sure to quit if we get something funky, i.e. something other than files or dirs

            __LA_MODE_T entryMode = archive_entry_mode(entry);
            PackageEntryType packageEntryType;
            QString entryPath = QString::fromUtf8(archive_entry_pathname_utf8(entry))
                    .normalized(QString::NormalizationForm_C);

            switch (entryMode & S_IFMT) {
            case S_IFREG:
                packageEntryType = PackageEntry_File;
                break;
            case S_IFDIR:
                packageEntryType = PackageEntry_Dir;
                break;
            default:
                throw Exception(Error::Package, "file %1 in the archive has the unsupported type (mode) 0%2").arg(entryPath).arg(int(entryMode & S_IFMT), 0, 8);
            }

            // Check if this entry is special (metadata vs. data)

            if (entryPath == u"--PACKAGE-HEADER--")
                packageEntryType = PackageEntry_Header;
            else if (entryPath.startsWith(u"--PACKAGE-FOOTER--"))
                packageEntryType = PackageEntry_Footer;
            else if (entryPath.startsWith(u"--"))
                throw Exception(Error::Package, "filename %1 in the archive starts with the reserved characters '--'").arg(entryPath);

            // The first (and only the first) file in every package needs to be --PACKAGE-HEADER--

            if (seenHeader == (packageEntryType == PackageEntry_Header))
                throw Exception(Error::Package, "the first (and only the first) file of the package must be --PACKAGE-HEADER--");

            // There cannot be and normal files after the first --PACKAGE-FOOTER--
            if (seenFooter && (packageEntryType != PackageEntry_Footer))
                throw Exception(Error::Package, "only --PACKAGE-FOOTER--* files are allowed at the end of the package");

            // The order of operations is a bit different between dirs and files, hence the lambda
            auto extractExtendedAttributes = [&]() {
#if defined(Q_OS_LINUX)
                const QString filePath = m_destinationPath + entryPath;
                archive_entry_xattr_reset(entry);
                while (true) {
                    const char *xattrNameRaw = nullptr;
                    const void *xattrValueRaw = nullptr;
                    size_t xattrValueSize = 0;

                    if (archive_entry_xattr_next(entry, &xattrNameRaw, &xattrValueRaw, &xattrValueSize) != ARCHIVE_OK)
                        break;
                    if (xattrNameRaw == nullptr || ((xattrValueRaw == nullptr) && (xattrValueSize != 0)))
                        continue;

                    const QByteArrayView xattrName { xattrNameRaw };
                    const QByteArrayView xattrValue { static_cast<const char *>(xattrValueRaw),
                                                    qsizetype(xattrValueSize) };

                    if (m_extendedAttributeCallback) {
                        // the callback will throw on error
                        m_extendedAttributeCallback(filePath, xattrName, xattrValue);
                    } else if (::setxattr(qPrintable(filePath), xattrNameRaw, xattrValueRaw, xattrValueSize, 0) != 0) {
                        throw Exception(errno, "could not set xattr '%1' for entry '%2'")
                            .arg(xattrName).arg(entryPath);
                    }

                    digest->addXattr(xattrName, xattrValue);
                }
#endif
            };

            switch (packageEntryType) {
            case PackageEntry_Dir:
                if (!entryPath.endsWith(u'/'))
                    throw Exception(Error::Package, "invalid archive entry '%1': directory name is missing '/' at the end").arg(entryPath);
                entryPath.chop(1);
                Q_FALLTHROUGH();

            case PackageEntry_File: {
                checkEntryPath(entryPath);

                // get the directory, where the new entry will be created
                QDir entryDir(QString(m_destinationPath + entryPath).section(u'/', 0, -2));
                if (!entryDir.exists())
                    throw Exception(Error::Package, "invalid archive entry '%1': parent directory is missing").arg(entryPath);

                digest->beginEntry(entryPath, (packageEntryType == PackageEntry_Dir),
                                   qint64(archive_entry_size(entry)));

                if (packageEntryType == PackageEntry_Dir) {
                    const QString entryName = entryPath.section(u'/', -1, -1);
#if defined(Q_OS_UNIX)
                    errno = 0;
                    if (!entryDir.mkdir(entryName))
                        throw Exception(errno, "could not create directory '%1'").arg(entryDir.filePath(entryName));
#else
                    if (!entryDir.mkdir(entryName))
                        throw Exception(Error::IO, "could not create directory '%1'").arg(entryDir.filePath(entryName));
#endif
                    if (m_report.includeExtendedAttributes())
                        extractExtendedAttributes();

                    archive_read_data_skip(ar);

                } else { // PackageEntry_File
                    f.setFileName(m_destinationPath + entryPath);
                    QFile::OpenMode openMode = QFile::WriteOnly | QFile::NewOnly;
                    bool modeIsFinal = false;

                    if (m_report.includeExtendedAttributes()) {
#if defined(Q_OS_LINUX)
                        // we need to mknod first, otherwise "security.*" xattrs don't work correctly.
                        // The mode has to be final before that: a valid security.evm makes it immutable
                        const mode_t finalMode = S_IRUSR | S_IWUSR | S_IRGRP | ((entryMode & S_IEXEC) ? S_IXUSR : 0);
                        if (::mknod(qPrintable(f.fileName()), S_IFREG | finalMode, 0) != 0)
                            throw Exception(errno, "could not create inode for file '%1'").arg(f.fileName());
                        // mknod applies the umask
                        if (::chmod(qPrintable(f.fileName()), finalMode) != 0)
                            throw Exception(errno, "could not set the mode of file '%1' before extracting its extended attributes").arg(f.fileName());
                        openMode = QFile::WriteOnly; // the inode exists now
                        modeIsFinal = true;
#endif
                        extractExtendedAttributes();
                    }

                    if (!f.open(openMode))
                        throw Exception(f, "could not create file");

                    if (!modeIsFinal && (entryMode & S_IEXEC))
                        f.setPermissions(f.permissions() | QFile::ExeUser);
                }

                m_report.addFile(entryPath);
                break;
            }
            case PackageEntry_Footer:
                seenFooter = true;
                break;
            case PackageEntry_Header:
                seenHeader = true;
                break;
            default:
                archive_read_data_skip(ar);
                continue;
            }

            if ((packageEntryType == PackageEntry_File) && (entryPath == u"info.yaml"))
                manifestDigest.emplace(QCryptographicHash::Sha256);

            // Read in the entry's data (which can be a normal file or header/footer metadata)

            if (archive_entry_size(entry)) {
                __LA_INT64_T readPosition = 0;

                for (bool fileFinished = false; !fileFinished; ) {
                    const char *buffer;
                    size_t bytesRead;
                    __LA_INT64_T offset;

                    switch (archive_read_data_block(ar, reinterpret_cast<const void **>(&buffer), &bytesRead, &offset)) {
                    case ARCHIVE_EOF:
                        fileFinished = true;
                        continue;
                    case ARCHIVE_OK:
                        break;
                    default:
                        throw ArchiveException(ar, "could not read from archive");
                    }

                    if (offset != readPosition)
                        throw Exception(Error::Package, "[libarchive] current read position (%1) does not match requested offset (%2)").arg(readPosition).arg(offset);

                    readPosition += __LA_INT64_T(bytesRead);

                    switch (packageEntryType) {
                    case PackageEntry_File: {
                        digest->addContent({ buffer, qsizetype(bytesRead) });
                        if (manifestDigest)
                            manifestDigest->addData({ buffer, qsizetype(bytesRead) });

                        qint64 bytesWritten = f.write(buffer, qint64(bytesRead));
                        if (bytesWritten != qint64(bytesRead)) {
                            throw Exception(f, "could only write %1 of %2 bytes to file")
                                .arg(bytesWritten).arg(bytesRead);
                        }
                        break;
                    }
                    // the header and footer are buffered in memory, so bound their attacker-controlled size
                    case PackageEntry_Header:
                        if ((header.size() + qsizetype(bytesRead)) > 1024*1024)
                            throw Exception(Error::Package, "the package's header is too big (> 1MB)");
                        header.append(buffer, qsizetype(bytesRead));
                        break;
                    case PackageEntry_Footer:
                        if ((footer.size() + qsizetype(bytesRead)) > 1024*1024)
                            throw Exception(Error::Package, "the package's footer is too big (> 1MB)");
                        footer.append(buffer, qsizetype(bytesRead));
                        break;
                    default:
                        break;
                    }
                }
            }

            // We finished reading an entry from the archive. Now we need to
            // post-process it, depending on its type

            switch (packageEntryType) {
            case PackageEntry_Header:
                processMetaData(header, digest, true /*header*/);
                break;

            case PackageEntry_File:
                f.close(); // flushes the write buffer
                if (f.error() != QFileDevice::NoError)
                    throw Exception(f, "could not close the file");
                if (manifestDigest)
                    m_report.setManifestDigest(manifestDigest->result());
                Q_FALLTHROUGH();

            case PackageEntry_Dir: {
                digest->endEntry((packageEntryType == PackageEntry_Dir)
                                 ? 0 : QFileInfo(m_destinationPath + entryPath).size());

                // Finally call the user's code to post-process whatever was extracted right now
                if (m_fileExtractedCallback)
                    m_fileExtractedCallback(entryPath);
                break;
            }
            default:
                break;
            }
        }

        // Finished extracting

        // We are only post-processing the footer now, because we allow for multiple --PACKAGE-FOOTER--
        // files in the archive, so we can only start processing them, when we are sure that there
        // are no more. This makes it easier for 3rd party tools like e.g. app-stores to add the required
        // signature metadata
        processMetaData(footer, digest, false /*footer*/);

        emit q->progress(1);

    } catch (const Exception &e) {
        if (!q->wasCanceled())
            setError(e.errorCode(), e.errorString());
    }

    if (ar)
        archive_read_free(ar);

    m_loop.quit();
}

void PackageExtractorPrivate::processMetaData(const QByteArray &metadata, std::optional<PackageDigest> &digest,
                                              bool isHeader) noexcept(false)
{
    QVector<QVariant> docs;
    try {
        docs = YamlParser::parseAllDocuments(metadata);
    } catch (const Exception &e) {
        throw Exception(Error::Package, "metadata is not a valid YAML document: %1")
                .arg(e.errorString());
    }

    const QString formatType = isHeader ? u"am-package-header"_s : u"am-package-footer"_s;
    int formatVersion = 0;
    try {
        // header version 3 selects the injective digest; the footer format didn't change
        QVector<YamlFormat> supportedFormats { { formatType, 2 }, { formatType, 1 } };
        if (isHeader)
            supportedFormats.prepend({ formatType, InstallationReport::LatestPackageFormatVersion });
        formatVersion = checkYamlFormat(docs, -2 /*at least 2 docs*/, supportedFormats).second;
    } catch (const Exception &e) {
        throw Exception(Error::Package, "metadata has an invalid format specification: %1").arg(e.errorString());
    }

    QVariantMap map = docs.at(1).toMap();

    if (isHeader) {
        const QString idField = (formatVersion == 1) ? u"applicationId"_s : u"packageId"_s;

        QString packageId = map.value(idField).toString();
        quint64 diskSpaceUsed = map.value(u"diskSpaceUsed"_s).toULongLong();

        if (packageId.isNull() || !PackageInfo::isValidApplicationId(packageId))
            throw Exception(Error::Package, "metadata has an invalid %2 field (%1)").arg(packageId).arg(idField);
        m_report.setPackageId(packageId);

        if (!diskSpaceUsed)
            throw Exception(Error::Package, "metadata has an invalid diskSpaceUsed field (%1)").arg(diskSpaceUsed);
        m_report.setDiskSpaceUsed(diskSpaceUsed);

        m_report.setExtraMetaData(map.value(u"extra"_s).toMap());
        m_report.setExtraSignedMetaData(map.value(u"extraSigned"_s).toMap());
        m_report.setIncludeExtendedAttributes(map.value(u"extendedAttributes"_s).toBool());

        m_report.setPackageFormatVersion(formatVersion);

        digest.emplace(formatVersion);
        digest->addHeader(map);

    } else { // footer(s)
        for (int i = 2; i < docs.size(); ++i)
            map.insert(docs.at(i).toMap());

        QByteArray packageDigest = QByteArray::fromHex(map.value(u"digest"_s).toString().toLatin1());

        if (packageDigest.isEmpty())
            throw Exception(Error::Package, "metadata is missing the digest field");
        m_report.setDigest(packageDigest);

        if (!digest)
            throw Exception("the package has no header");

        QByteArray calculatedDigest = digest->result();
        if (calculatedDigest != packageDigest)
            throw Exception(Error::Package, "package digest mismatch (is %1, but should be %2").arg(calculatedDigest.toHex()).arg(packageDigest.toHex());

        m_report.setStoreSignature(QByteArray::fromBase64(map.value(u"storeSignature"_s).toString().toLatin1()));
        m_report.setDeveloperSignature(QByteArray::fromBase64(map.value(u"developerSignature"_s).toString().toLatin1()));
    }
}

void PackageExtractorPrivate::setError(Error errorCode, const QString &errorString)
{
    m_failed = true;

    // only the first error is the one that counts!
    if (m_errorCode == Error::None) {
        m_errorCode = errorCode;
        m_errorString = errorString;
    }
}


void PackageExtractorPrivate::download(const QUrl &url)
{
    QNetworkRequest request(url);
    m_reply = m_nam->get(request);

#if defined(Q_OS_UNIX)
    // This is an ugly hack, but it allows us to use FIFOs in the unit tests.
    // (the problem being, that bytesAvailable() on a QFile wrapping a FIFO will always return 0)

    if (url.isLocalFile()) {
        struct stat statBuffer;
        if (stat(qPrintable(url.toLocalFile()), &statBuffer) == 0) {
            if (S_ISFIFO(statBuffer.st_mode)) {
                m_downloadingFromFIFO = true;
            }
        }
    }
#endif

    connect(m_reply, &QNetworkReply::errorOccurred,
            this, &PackageExtractorPrivate::networkError);
    connect(m_reply, &QNetworkReply::downloadProgress,
            this, &PackageExtractorPrivate::downloadProgressChanged);
}

void PackageExtractorPrivate::networkError(QNetworkReply::NetworkError)
{
    setError(Error::Network, qobject_cast<QNetworkReply *>(sender())->errorString());
    QMetaObject::invokeMethod(&m_loop, "quit", Qt::QueuedConnection);
}

void PackageExtractorPrivate::downloadProgressChanged(qint64 downloaded, qint64 total)
{
    Q_UNUSED(downloaded)
    m_downloadTotal = total;
}

QT_END_NAMESPACE_AM

#include "moc_packageextractor.cpp"

#include "moc_packageextractor_p.cpp"
