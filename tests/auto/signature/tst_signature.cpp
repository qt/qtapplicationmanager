// Copyright (C) 2021 The Qt Company Ltd.
// Copyright (C) 2019 Luxoft Sweden AB
// Copyright (C) 2018 Pelagicore AG
// SPDX-License-Identifier: LicenseRef-Qt-Commercial OR GPL-3.0-only

#include <QtCore/QtCore>
#include <QtTest/QtTest>

#include "global.h"
#include "signature.h"
#include "exception.h"
#if !defined(Q_OS_WINDOWS)
#  include "libcryptofunction.h"
#endif

using namespace Qt::StringLiterals;

QT_USE_NAMESPACE_AM

class tst_Signature : public QObject
{
    Q_OBJECT

public:
    tst_Signature();

private Q_SLOTS:
    void initTestCase();
    void basicCheck();
    void crossPlatform_data();
    void crossPlatform();
    void pqSignAndVerify();
    void pqCrossVerify();
    void noEmbeddedIntermediates();
    void noAttachedContent();
    void certificateData();
    void createSignature_data();
    void createSignature();
    void verifySignature_data();
    void verifySignature();
    void verifyCertBinding_data();
    void verifyCertBinding();
    void verifyCertHuge();
    void certificateVersion();
    void malformedVersion();
    void capabilityLoophole();
    void minimumVersionFloor_data();
    void minimumVersionFloor();
    void storeMinimumVersionFloor();
    void maximumVersion_data();
    void maximumVersion();
    void storeMaximumVersion();

private:
    void parseInfo(const QByteArray &openSslInfo, QVariantMap &info);

    bool m_createNativeSignature = false;
    QByteArray m_signingP12;
    QByteArray m_signingNarrowP12;
    QByteArray m_signingHugeP12;
    QByteArray m_signingLegacyP12;
    QByteArray m_signingMultiversionP12;
    QByteArray m_signingPkgidOnlyP12;
    QByteArray m_signingNoKeyP12;
    QByteArray m_signingPassword;
    QByteArrayList m_verifyingPEM;
    QByteArray m_signingMldsa65P12;
    QByteArrayList m_verifyingMldsa65PEM;

    QByteArray m_p7Hash;
    QString m_p7OpenSsl;
    QString m_p7WinCrypt;

    QVariantMap m_caInfo;
    QVariantMap m_devcaInfo;
    QVariantMap m_devInfo;
};

tst_Signature::tst_Signature()
{
    m_createNativeSignature = qEnvironmentVariableIsSet("AM_CREATE_SIGNATURE_FILE");

    m_p7Hash = "p7Hash\n";
    m_p7OpenSsl = u":/signature-openssl.p7"_s;
    m_p7WinCrypt = u":/signature-wincrypt.p7"_s;
}

void tst_Signature::parseInfo(const QByteArray &opensslInfo, QVariantMap &info)
{
    const QStringList lines = QString::fromUtf8(opensslInfo).split(u'\n');
    for (const QString &line : lines) {
        if (line.isEmpty())
            continue;
        const int eq = line.indexOf(u'=');
        QVERIFY2(eq > 0, qPrintable(line));
        const QString key = line.left(eq).trimmed();
        const QString value = line.mid(eq + 1).trimmed();
        QVERIFY2(!key.isEmpty(), qPrintable(line));
        QVERIFY2(!value.isEmpty(), qPrintable(line));
        info.insert(key, value);
    }
}

void tst_Signature::initTestCase()
{
    QFile s(u":/signing.p12"_s);
    QVERIFY(s.open(QIODevice::ReadOnly));
    m_signingP12 = s.readAll();
    QVERIFY(!m_signingP12.isEmpty());

    QFile sn(u":/signing-narrow.p12"_s);
    QVERIFY(sn.open(QIODevice::ReadOnly));
    m_signingNarrowP12 = sn.readAll();
    QVERIFY(!m_signingNarrowP12.isEmpty());

    QFile sh(u":/signing-huge.p12"_s);
    QVERIFY(sh.open(QIODevice::ReadOnly));
    m_signingHugeP12 = sh.readAll();
    QVERIFY(!m_signingHugeP12.isEmpty());

    QFile sl(u":/signing-legacy.p12"_s);
    QVERIFY(sl.open(QIODevice::ReadOnly));
    m_signingLegacyP12 = sl.readAll();
    QVERIFY(!m_signingLegacyP12.isEmpty());

    QFile smv(u":/signing-multiversion.p12"_s);
    QVERIFY(smv.open(QIODevice::ReadOnly));
    m_signingMultiversionP12 = smv.readAll();
    QVERIFY(!m_signingMultiversionP12.isEmpty());

    QFile spo(u":/signing-pkgidonly.p12"_s);
    QVERIFY(spo.open(QIODevice::ReadOnly));
    m_signingPkgidOnlyP12 = spo.readAll();
    QVERIFY(!m_signingPkgidOnlyP12.isEmpty());

    QFile snk(u":/signing-no-key.p12"_s);
    QVERIFY(snk.open(QIODevice::ReadOnly));
    m_signingNoKeyP12 = snk.readAll();
    QVERIFY(!m_signingNoKeyP12.isEmpty());

    QFile v(u":/verifying.crt"_s);
    QVERIFY(v.open(QIODevice::ReadOnly));
    m_verifyingPEM << v.readAll();
    QVERIFY(!m_verifyingPEM.first().isEmpty());

    QFile smd(u":/signing-mldsa65.p12"_s);
    QVERIFY(smd.open(QIODevice::ReadOnly));
    m_signingMldsa65P12 = smd.readAll();
    QVERIFY(!m_signingMldsa65P12.isEmpty());

    QFile vmd(u":/verifying-mldsa65.crt"_s);
    QVERIFY(vmd.open(QIODevice::ReadOnly));
    m_verifyingMldsa65PEM << vmd.readAll();
    QVERIFY(!m_verifyingMldsa65PEM.first().isEmpty());

    QFile cai(u":/root-ca.info"_s);
    QVERIFY(cai.open(QIODevice::ReadOnly));
    parseInfo(cai.readAll(), m_caInfo);
    QVERIFY(!m_caInfo.isEmpty());

    QFile dcai(u":/dev-ca.info"_s);
    QVERIFY(dcai.open(QIODevice::ReadOnly));
    parseInfo(dcai.readAll(), m_devcaInfo);
    QVERIFY(!m_devcaInfo.isEmpty());

    QFile di(u":/dev.info"_s);
    QVERIFY(di.open(QIODevice::ReadOnly));
    parseInfo(di.readAll(), m_devInfo);
    QVERIFY(!m_devInfo.isEmpty());

    m_signingPassword = "password";

    if (m_createNativeSignature) {
        QString nativeFile;
#if defined(QT_AM_USE_LIBCRYPTO)
        nativeFile = m_p7OpenSsl;
#elif defined(Q_OS_WINDOWS)
        nativeFile = m_p7WinCrypt;
#else
        static_assert(false);
#endif
        QVERIFY(!nativeFile.isEmpty());
        QFile f(QString::fromLatin1(AM_TESTSOURCE_DIR "/../signature") + nativeFile.mid(1));
        QVERIFY2(f.open(QFile::WriteOnly | QFile::Truncate), qPrintable(f.errorString()));

        Signature s(m_p7Hash);
        QByteArray signature;
        QVERIFY_THROWS_NO_EXCEPTION(signature = s.create(m_signingP12, m_signingPassword));
        QVERIFY(!signature.isEmpty());
        QCOMPARE(f.write(signature), signature.size());

        qInfo() << "Creating signature file" << f.fileName() << "because $AM_CREATE_SIGNATURE_FILE is set.";
        QSKIP("Only creating signature");
        return;
    }
}

#define AM_VERIFY_THROWS_EXCEPTION(error_string, ...) \
do {\
        bool qverify_throws_exception_did_not_throw = false; \
        QT_TRY {\
            __VA_ARGS__; \
            QTest::qFail("Expected Exception with error string " #error_string " to be thrown" \
                         " but no exception caught", __FILE__, __LINE__); \
            qverify_throws_exception_did_not_throw = true; \
    } QT_CATCH (const Exception &e) { \
        if (!e.errorString().contains(error_string)) { \
            QString es = u"Exception was caught, but the error string does not match:\n" \
                         "  Expected: \"*" #error_string "*\"\n" \
                         "  Caught  : \"%1\""_s.arg(e.errorString()); \
            QTest::qFail(qPrintable(es), __FILE__, __LINE__); \
        } \
        /* success */ \
    } QT_CATCH (...) {\
            QTest::qCaught("Exception", __FILE__, __LINE__); \
            QTEST_FAIL_ACTION; \
    }\
    if (qverify_throws_exception_did_not_throw) \
        QTEST_FAIL_ACTION; \
} while (false)

void tst_Signature::basicCheck()
{
    if (m_createNativeSignature)
        QSKIP("Only creating signature");

    QByteArray hash("foo");
    Signature s(hash);
    QByteArray signature;
    QVERIFY_THROWS_NO_EXCEPTION(signature = s.create(m_signingP12, m_signingPassword));
    QVERIFY(!signature.isEmpty());

    Signature s2(hash + "bar");
    QByteArray signature2;
    QVERIFY_THROWS_NO_EXCEPTION(signature2 = s2.create(m_signingP12, m_signingPassword));
    QVERIFY(!signature2.isEmpty());
    QVERIFY(signature != signature2);

    Signature::VerificationResult result;
    QVERIFY_THROWS_NO_EXCEPTION(result = s.verify(signature, m_verifyingPEM));
    QVERIFY(result.isValid());
    QVERIFY_THROWS_NO_EXCEPTION(result = s2.verify(signature2, m_verifyingPEM));
    QVERIFY(result.isValid());
    AM_VERIFY_THROWS_EXCEPTION(u"Failed to verify", s.verify(signature2, m_verifyingPEM));
    AM_VERIFY_THROWS_EXCEPTION(u"Failed to verify", s2.verify(signature, m_verifyingPEM));

    AM_VERIFY_THROWS_EXCEPTION(u"not parse", s.create(m_signingP12, m_signingPassword + "not"));
    AM_VERIFY_THROWS_EXCEPTION(u"not read", s.create(QByteArray(), m_signingPassword).isEmpty());

    Signature s3(QByteArray(4096, 'x'));
    QVERIFY_THROWS_NO_EXCEPTION(QVERIFY(!s3.create(m_signingP12, m_signingPassword).isEmpty()));

    AM_VERIFY_THROWS_EXCEPTION(u"Failed to verify", s.verify(signature, QByteArrayList()));
    AM_VERIFY_THROWS_EXCEPTION(u"not load", s.verify(signature, QByteArrayList() << m_signingP12));
#if defined(Q_OS_WINDOWS)
    // Windows reads and verifies the PKCS#7 data in one function call
    const QString brokenSigError = u"ASN1 bad tag"_s;
#else
    const QString brokenSigError = u"not read"_s;
#endif
    AM_VERIFY_THROWS_EXCEPTION(brokenSigError, s.verify(hash, m_verifyingPEM));

    Signature s4 { QByteArray() };
    AM_VERIFY_THROWS_EXCEPTION(u"cannot sign an empty hash value", s4.create(m_signingP12, m_signingPassword));

    AM_VERIFY_THROWS_EXCEPTION(u"private key", s.create(m_signingNoKeyP12, m_signingPassword));
}

void tst_Signature::crossPlatform_data()
{
    QTest::addColumn<QString>("p7File");
    QTest::newRow("OpenSSL") << m_p7OpenSsl;
    // TODO: re-enable once signature-wincrypt.p7 has been regenerated on Windows for the new
    //       test-certificate set (run tst_signature with $AM_CREATE_SIGNATURE_FILE on Windows).
    //QTest::newRow("WinCrypt") << m_p7WinCrypt;
    QTest::newRow("Legacy-SHA1") << u":/signature-legacy-sha1.p7"_s;
}

void tst_Signature::crossPlatform()
{
    QFETCH(QString, p7File);

    QFile f(p7File);
    QVERIFY(f.open(QIODevice::ReadOnly));
    QByteArray sig = f.readAll();
    QVERIFY(!sig.isEmpty());

    Signature s(m_p7Hash);
    QVERIFY_THROWS_NO_EXCEPTION(s.verify(sig, m_verifyingPEM));
}

void tst_Signature::pqSignAndVerify()
{
    const QByteArray hash("foo");
    Signature s(hash);
    QByteArray sig;
#if defined(Q_OS_WINDOWS)
    // no way to tell whether this Windows build supports ML-DSA
    try {
        sig = s.create(m_signingMldsa65P12, m_signingPassword);
    } catch (const Exception &e) {
        QSKIP(qPrintable(u"ML-DSA is not supported: "_s + e.errorString()));
    }
#else
    // also covers the macOS LibreSSL: version() is 0 there
    if (LibCryptoFunctionBase::version() < 0x30500000L)
        QSKIP("ML-DSA needs OpenSSL >= 3.5");
    QVERIFY_THROWS_NO_EXCEPTION(sig = s.create(m_signingMldsa65P12, m_signingPassword));
#endif
    QVERIFY(!sig.isEmpty());

    Signature::VerificationResult result;
    QVERIFY_THROWS_NO_EXCEPTION(result = s.verify(sig, m_verifyingMldsa65PEM));
    QVERIFY(result.isValid());
    QVERIFY(result.signer().isValid());
    QVERIFY(!result.issuers().isEmpty());
    QVERIFY(result.issuers().constFirst().isValid());
    QVERIFY(result.issuers().size() >= 2);

    Signature other(hash + "bar");
    AM_VERIFY_THROWS_EXCEPTION(u"Failed to verify", other.verify(sig, m_verifyingMldsa65PEM));
    AM_VERIFY_THROWS_EXCEPTION(u"Failed to verify", s.verify(sig, m_verifyingPEM));
}

void tst_Signature::pqCrossVerify()
{
#if defined(Q_OS_WINDOWS)
    // no way to tell whether this Windows build supports ML-DSA: probe by signing
    try {
        Signature("foo").create(m_signingMldsa65P12, m_signingPassword);
    } catch (const Exception &e) {
        QSKIP(qPrintable(u"ML-DSA is not supported: "_s + e.errorString()));
    }
#else
    if (LibCryptoFunctionBase::version() < 0x30500000L)
        QSKIP("ML-DSA needs OpenSSL >= 3.5");
#endif

    QFile f(u":/signature-mldsa65-openssl.p7"_s);
    QVERIFY(f.open(QIODevice::ReadOnly));
    const QByteArray sig = f.readAll();
    QVERIFY(!sig.isEmpty());

    Signature s(m_p7Hash);
    QVERIFY_THROWS_NO_EXCEPTION(s.verify(sig, m_verifyingMldsa65PEM));
}

void tst_Signature::noEmbeddedIntermediates()
{
    // the signature embeds the dev CA: it must not be used to complete the chain
    QFile f(u":/signature-embedded-intermediate.p7"_s);
    QVERIFY(f.open(QIODevice::ReadOnly));
    const QByteArray sig = f.readAll();
    QVERIFY(!sig.isEmpty());

    QFile v(u":/verifying.crt"_s);
    QVERIFY(v.open(QIODevice::ReadOnly));
    const QByteArray rootAndDevCa = v.readAll();
    const QByteArray endMarker = "-----END CERTIFICATE-----";
    const qsizetype split = rootAndDevCa.indexOf(endMarker);
    QVERIFY(split > 0);
    const QByteArray rootOnly = rootAndDevCa.left(split + endMarker.size()) + '\n';

    Signature s(m_p7Hash);
    AM_VERIFY_THROWS_EXCEPTION(u"Failed to verify", s.verify(sig, { rootOnly }));
    QVERIFY_THROWS_NO_EXCEPTION(s.verify(sig, { rootAndDevCa }));
}

void tst_Signature::noAttachedContent()
{
    QFile f(u":/signature-attached.p7"_s);
    QVERIFY(f.open(QIODevice::ReadOnly));
    const QByteArray sig = f.readAll();
    QVERIFY(!sig.isEmpty());

    Signature s(m_p7Hash);
    AM_VERIFY_THROWS_EXCEPTION(u"Failed to verify", s.verify(sig, m_verifyingPEM));
}

void tst_Signature::certificateData()
{
    QByteArray hash("foo");
    Signature s(hash);
    QByteArray signature;
    QVERIFY_THROWS_NO_EXCEPTION(signature = s.create(m_signingP12, m_signingPassword));
    QVERIFY(!signature.isEmpty());

    Signature::VerificationResult result;
    QVERIFY_THROWS_NO_EXCEPTION(result = s.verify(signature, m_verifyingPEM));

    QVERIFY(result.isValid());
    const auto signer = result.signer();
    QVERIFY(signer.isValid());
    QVERIFY(!result.issuers().isEmpty());
    const auto issuer = result.issuers().constFirst();
    QVERIFY(issuer.isValid());

    const QString expectedIssuerSerial = m_devcaInfo.value(u"serial"_s).toString();
    const QDateTime expectedIssuerNotBefore = QDateTime::fromString(m_devcaInfo.value(u"notBefore"_s).toString().simplified(), u"MMM d HH:mm:ss yyyy t"_s);
    const QDateTime expectedIssuerNotAfter = QDateTime::fromString(m_devcaInfo.value(u"notAfter"_s).toString().simplified(), u"MMM d HH:mm:ss yyyy t"_s);
    const QString expectedIssuerSHA256 = m_devcaInfo.value(u"sha256 Fingerprint"_s).toString().toLower();


    // these 2 are always set this way for issuer certificates
    QCOMPARE(int(issuer.keyUsages()),
             int(Certificate::KeyUsage::KeyCertSign | Certificate::KeyUsage::CRLSign));
    QCOMPARE(issuer.subjectAlternativeNames(), QStringList { });

    QCOMPARE(issuer.serialNumber(), expectedIssuerSerial);
    QCOMPARE(issuer.validityNotBefore(), expectedIssuerNotBefore);
    QCOMPARE(issuer.validityNotAfter(), expectedIssuerNotAfter);

    QCOMPARE(issuer.fingerprintAsString(), expectedIssuerSHA256);

    const QVariantMap issuerSubject {
        { u"commonName"_s, u"Pelagicore Developer CA"_s },
        { u"countryName"_s, u"DE"_s },
        { u"organizationName"_s, u"Pelagicore AG"_s },
        { u"organizationUnitName"_s, u"Developer Relations"_s }
    };
    QCOMPARE(issuer.subject(), issuerSubject);

    const QString expectedSignerSerial = m_devInfo.value(u"serial"_s).toString();
    const QDateTime expectedSignerNotBefore = QDateTime::fromString(m_devInfo.value(u"notBefore"_s).toString().simplified(), u"MMM d HH:mm:ss yyyy t"_s);
    const QDateTime expectedSignerNotAfter = QDateTime::fromString(m_devInfo.value(u"notAfter"_s).toString().simplified(), u"MMM d HH:mm:ss yyyy t"_s);
    const QString expectedSignerSHA256 = m_devInfo.value(u"sha256 Fingerprint"_s).toString().toLower();

    QCOMPARE(signer.keyUsages(), Certificate::KeyUsage::DigitalSignature
                                     | Certificate::KeyUsage::NonRepudiation
                                     | Certificate::KeyUsage::KeyEncipherment
                                     | Certificate::KeyUsage::DecipherOnly);
    QCOMPARE(signer.serialNumber(), expectedSignerSerial);
    QStringList ssans { u"qtam://packageid/other-*"_s, u"qtam://packageid/test-pkg"_s,
                        u"qtam://applicationid/*"_s, u"qtam://category/*"_s,
                        u"qtam://capability/*"_s, u"qtam://runtime/*"_s,
                        u"qtam://version/6.12"_s };
    QCOMPARE(signer.subjectAlternativeNames(), ssans);
    QCOMPARE(signer.validityNotBefore(), expectedSignerNotBefore);
    QCOMPARE(signer.validityNotAfter(), expectedSignerNotAfter);

    QCOMPARE(signer.fingerprintAsString(), expectedSignerSHA256);

    const QVariantMap signerSubject {
        { u"commonName"_s, u"Developer 1"_s },
        { u"countryName"_s, u"DE"_s },
        { u"organizationName"_s, u"Developer 1 GmbH"_s }
    };
    QCOMPARE(signer.subject(), signerSubject);
}

void tst_Signature::verifySignature_data()
{
    QTest::addColumn<int>("keyUsage");
    QTest::addColumn<QString>("subjectAlternativeName");
    QTest::addColumn<QString>("errorString");

    QTest::newRow("none") << 0 << QString { } << QString { };
    QTest::newRow("full") << int(Certificate::KeyUsage::DigitalSignature
                                 | Certificate::KeyUsage::NonRepudiation
                                 | Certificate::KeyUsage::KeyEncipherment
                                 | Certificate::KeyUsage::DecipherOnly) // == 0x107
                          << u"test-pkg"_s
                          << QString { };
    QTest::newRow("multiple-shas") << 0x107 << u"test-pkg"_s
                                   << QString { };
    QTest::newRow("wrong-keyusage") << 0x7 << u"test-pkg"_s
                                    << u"Key usage mismatch on certificate: expected 0x007, but got 0x107"_s;
    QTest::newRow("wrong-san") << 0x107 << u"test+pkg"_s
                               << u"Package ID mismatch: the certificate only allows"_s;
}

void tst_Signature::verifySignature()
{
    QFETCH(int, keyUsage);
    QFETCH(QString, subjectAlternativeName);
    QFETCH(QString, errorString);

    QByteArray hash("foo");
    Signature s(hash);
    QByteArray signature;
    QVERIFY_THROWS_NO_EXCEPTION(signature = s.create(m_signingP12, m_signingPassword));
    QVERIFY(!signature.isEmpty());

    if (keyUsage)
        s.requireKeyUsage(Certificate::KeyUsages(keyUsage));
    if (!subjectAlternativeName.isEmpty())
        s.requirePackageId(subjectAlternativeName);

    Signature::VerificationResult result;
    try {
        result = s.verify(signature, m_verifyingPEM);
        QVERIFY2(errorString.isEmpty(), "Verification should have failed");

        QVERIFY(result.isValid());
        QVERIFY(result.signer().isValid());
        QVERIFY(!result.issuers().isEmpty());
        QVERIFY(result.issuers().constFirst().isValid());
    } catch (const Exception &e) {
        QVERIFY2(!errorString.isEmpty(), qPrintable(u"Verification should have succeeded, but failed with: %1"_s
                                                        .arg(e.errorString())));
        QVERIFY2(e.errorString().contains(errorString), qPrintable(e.errorString()));
    }
}

void tst_Signature::createSignature_data()
{
    QTest::addColumn<int>("keyUsage");
    QTest::addColumn<QString>("subjectAlternativeName");
    QTest::addColumn<QString>("errorString");

    QTest::newRow("none") << 0 << QString { } << QString { };
    QTest::newRow("full") << int(Certificate::KeyUsage::DigitalSignature
                                 | Certificate::KeyUsage::NonRepudiation
                                 | Certificate::KeyUsage::KeyEncipherment
                                 | Certificate::KeyUsage::DecipherOnly) // == 0x107
                          << u"test-pkg"_s
                          << QString { };
    QTest::newRow("other") << 0x107 << u"other-foo"_s
                           << u""_s;
    QTest::newRow("wrong-keyusage") << 0x7 << u"test-pkg"_s
                                    << u"Key usage mismatch on certificate: expected 0x007, but got 0x107"_s;
    QTest::newRow("wrong-san") << 0x107 << u"test+pkg"_s
                               << u"Package ID mismatch: the certificate only allows"_s;
}

void tst_Signature::createSignature()
{
    QFETCH(int, keyUsage);
    QFETCH(QString, subjectAlternativeName);
    QFETCH(QString, errorString);

    QByteArray hash("foo");
    Signature s(hash);
    QByteArray signature;

    if (keyUsage)
        s.requireKeyUsage(Certificate::KeyUsages(keyUsage));
    if (!subjectAlternativeName.isEmpty())
        s.requirePackageId(subjectAlternativeName);

    try {
        signature = s.create(m_signingP12, m_signingPassword);
        QVERIFY2(errorString.isEmpty(), "Creation should have failed");

        QVERIFY(!signature.isEmpty());
    } catch (const Exception &e) {
        QVERIFY2(!errorString.isEmpty(), qPrintable(u"Creation should have succeeded, but failed with: %1"_s
                                                        .arg(e.errorString())));
        QVERIFY2(e.errorString().contains(errorString), qPrintable(e.errorString()));
    }

}

void tst_Signature::verifyCertBinding_data()
{
    // The "narrow" cert grants exactly:
    //   applicationid/test-app, capability/cap-allowed, category/test-category, runtime/qml
    // The "permissive" cert (dev-1) grants:
    //   applicationid/*, capability/*, category/*, runtime/*

    QTest::addColumn<bool>("usePermissiveCert");
    QTest::addColumn<QString>("kind"); // "applicationid" | "capability" | "category" | "runtime"
    QTest::addColumn<QStringList>("required");
    QTest::addColumn<QString>("errorString");

    // applicationid
    QTest::newRow("appid-exact-match")     << false << u"applicationid"_s << QStringList { u"test-app"_s }                << QString { };
    QTest::newRow("appid-no-match")        << false << u"applicationid"_s << QStringList { u"rogue-app"_s }               << u"Application ID mismatch"_s;
    QTest::newRow("appid-empty-bypass")    << false << u"applicationid"_s << QStringList { }                              << QString { };
    QTest::newRow("appid-one-of-two-bad")  << false << u"applicationid"_s << QStringList { u"test-app"_s, u"rogue-app"_s } << u"Application ID mismatch"_s;
    QTest::newRow("appid-wildcard")        << true  << u"applicationid"_s << QStringList { u"anything-goes"_s }           << QString { };

    // capability
    QTest::newRow("cap-exact-match")       << false << u"capability"_s    << QStringList { u"cap-allowed"_s }             << QString { };
    QTest::newRow("cap-no-match")          << false << u"capability"_s    << QStringList { u"forbidden-cap"_s }           << u"Capabilities mismatch"_s;
    QTest::newRow("cap-empty-bypass")      << false << u"capability"_s    << QStringList { }                              << QString { };
    QTest::newRow("cap-one-of-two-bad")    << false << u"capability"_s    << QStringList { u"cap-allowed"_s, u"forbidden-cap"_s } << u"Capabilities mismatch"_s;
    QTest::newRow("cap-wildcard")          << true  << u"capability"_s    << QStringList { u"fancy-cap"_s }               << QString { };

    // category
    QTest::newRow("cat-exact-match")       << false << u"category"_s      << QStringList { u"test-category"_s }           << QString { };
    QTest::newRow("cat-no-match")          << false << u"category"_s      << QStringList { u"wrong-category"_s }          << u"Categories mismatch"_s;
    QTest::newRow("cat-empty-bypass")      << false << u"category"_s      << QStringList { }                              << QString { };
    QTest::newRow("cat-one-of-two-bad")    << false << u"category"_s      << QStringList { u"test-category"_s, u"wrong-category"_s } << u"Categories mismatch"_s;
    QTest::newRow("cat-wildcard")          << true  << u"category"_s      << QStringList { u"fancy-category"_s }          << QString { };

    // runtime
    QTest::newRow("runtime-exact-match")   << false << u"runtime"_s       << QStringList { u"qml"_s }                     << QString { };
    QTest::newRow("runtime-no-match")      << false << u"runtime"_s       << QStringList { u"qml-inprocess"_s }           << u"Runtimes mismatch"_s;
    QTest::newRow("runtime-empty-bypass")  << false << u"runtime"_s       << QStringList { }                              << QString { };
    QTest::newRow("runtime-one-of-two-bad")<< false << u"runtime"_s       << QStringList { u"qml"_s, u"qml-inprocess"_s } << u"Runtimes mismatch"_s;
    QTest::newRow("runtime-wildcard")      << true  << u"runtime"_s       << QStringList { u"qml-inprocess"_s }           << QString { };
}

void tst_Signature::verifyCertBinding()
{
    QFETCH(bool, usePermissiveCert);
    QFETCH(QString, kind);
    QFETCH(QStringList, required);
    QFETCH(QString, errorString);

    const QByteArray &signingP12 = usePermissiveCert ? m_signingP12 : m_signingNarrowP12;

    QByteArray hash("foo");
    Signature s(hash);
    QByteArray signature;
    QVERIFY_THROWS_NO_EXCEPTION(signature = s.create(signingP12, m_signingPassword));
    QVERIFY(!signature.isEmpty());

    if (kind == u"applicationid"_s)
        s.requireApplicationIds(required);
    else if (kind == u"capability"_s)
        s.requireCapabilities(required);
    else if (kind == u"category"_s)
        s.requireCategories(required);
    else if (kind == u"runtime"_s)
        s.requireRuntimes(required);
    else
        QFAIL("unknown kind");

    try {
        (void) s.verify(signature, m_verifyingPEM);
        QVERIFY2(errorString.isEmpty(), "Verification should have failed");
    } catch (const Exception &e) {
        QVERIFY2(!errorString.isEmpty(), qPrintable(u"Verification should have succeeded, but failed with: %1"_s
                                                        .arg(e.errorString())));
        QVERIFY2(e.errorString().contains(errorString), qPrintable(e.errorString()));
    }
}

void tst_Signature::verifyCertHuge()
{
#if defined(Q_OS_MACOS)
    // libressl limits SAN entries to 256
    QSKIP("libressl cannot load the huge test certificate");
#endif

    // The "huge" cert grants exactly:
    //   100 package-ids   : pkg-huge-001 .. pkg-huge-100
    //   100 app-ids       : app-huge-001 .. app-huge-100
    //   1000 capabilities : cap-huge-0001 .. cap-huge-1000
    //   200 categories    : cat-huge-001 .. cat-huge-200
    // The cert is used to confirm that there are no length limits anywhere in the
    // signing/verification chain.

    QStringList allPackageIds;
    for (int i = 1; i <= 100; ++i)
        allPackageIds << u"pkg-huge-%1"_s.arg(i, 3, 10, QChar(u'0'));
    QStringList allApplicationIds;
    for (int i = 1; i <= 100; ++i)
        allApplicationIds << u"app-huge-%1"_s.arg(i, 3, 10, QChar(u'0'));
    QStringList allCapabilities;
    for (int i = 1; i <= 1000; ++i)
        allCapabilities << u"cap-huge-%1"_s.arg(i, 4, 10, QChar(u'0'));
    QStringList allCategories;
    for (int i = 1; i <= 200; ++i)
        allCategories << u"cat-huge-%1"_s.arg(i, 3, 10, QChar(u'0'));

    QByteArray hash("foo");
    Signature s(hash);
    QByteArray signature;
    QVERIFY_THROWS_NO_EXCEPTION(signature = s.create(m_signingHugeP12, m_signingPassword));
    QVERIFY(!signature.isEmpty());

    // 1) the cert really exposes all 1400 binding entries
    Signature inspect(hash);
    Signature::VerificationResult plain;
    QVERIFY_THROWS_NO_EXCEPTION(plain = inspect.verify(signature, m_verifyingPEM));
    QCOMPARE(plain.signer().packageIds().size(), allPackageIds.size());
    QCOMPARE(plain.signer().applicationIds().size(), allApplicationIds.size());
    QCOMPARE(plain.signer().capabilities().size(), allCapabilities.size());
    QCOMPARE(plain.signer().categories().size(), allCategories.size());
    QCOMPARE(plain.signer().packageIds(), allPackageIds);
    QCOMPARE(plain.signer().applicationIds(), allApplicationIds);
    QCOMPARE(plain.signer().capabilities(), allCapabilities);
    QCOMPARE(plain.signer().categories(), allCategories);

    // 2) requiring all 1400 entries at once must verify without truncation
    s.requireApplicationIds(allApplicationIds);
    s.requireCapabilities(allCapabilities);
    s.requireCategories(allCategories);
    Signature::VerificationResult result;
    QVERIFY_THROWS_NO_EXCEPTION(result = s.verify(signature, m_verifyingPEM));
    QVERIFY(result.isValid());

    // packageId is a single value: check the first, last and one in between
    for (const QString &pkg : { u"pkg-huge-001"_s, u"pkg-huge-050"_s, u"pkg-huge-100"_s }) {
        Signature sp(hash);
        QByteArray sigp;
        QVERIFY_THROWS_NO_EXCEPTION(sigp = sp.create(m_signingHugeP12, m_signingPassword));
        sp.requirePackageId(pkg);
        QVERIFY_THROWS_NO_EXCEPTION(sp.verify(sigp, m_verifyingPEM));
    }

    // 3) an entry just outside each range must still be rejected
    {
        Signature sn(hash);
        QByteArray sign;
        QVERIFY_THROWS_NO_EXCEPTION(sign = sn.create(m_signingHugeP12, m_signingPassword));
        sn.requirePackageId(u"pkg-huge-101"_s);
        AM_VERIFY_THROWS_EXCEPTION(u"Package ID mismatch", sn.verify(sign, m_verifyingPEM));
    }
    {
        Signature sn(hash);
        QByteArray sign;
        QVERIFY_THROWS_NO_EXCEPTION(sign = sn.create(m_signingHugeP12, m_signingPassword));
        sn.requireApplicationIds(allApplicationIds + QStringList { u"app-huge-101"_s });
        AM_VERIFY_THROWS_EXCEPTION(u"Application ID mismatch", sn.verify(sign, m_verifyingPEM));
    }
    {
        Signature sn(hash);
        QByteArray sign;
        QVERIFY_THROWS_NO_EXCEPTION(sign = sn.create(m_signingHugeP12, m_signingPassword));
        sn.requireCapabilities(allCapabilities + QStringList { u"cap-huge-1001"_s });
        AM_VERIFY_THROWS_EXCEPTION(u"Capabilities mismatch", sn.verify(sign, m_verifyingPEM));
    }
    {
        Signature sn(hash);
        QByteArray sign;
        QVERIFY_THROWS_NO_EXCEPTION(sign = sn.create(m_signingHugeP12, m_signingPassword));
        sn.requireCategories(allCategories + QStringList { u"cat-huge-201"_s });
        AM_VERIFY_THROWS_EXCEPTION(u"Categories mismatch", sn.verify(sign, m_verifyingPEM));
    }
}

void tst_Signature::certificateVersion()
{
    // dev-1 carries a "qtam://version/6.12" SAN              -> 6.12
    // dev-pkgidonly has a key-usage and a package-id SAN only -> 6.11
    // dev-legacy has no SANs and no key-usage                 -> 6.10
    QByteArray hash("foo");

    const auto versionOf = [&](const QByteArray &p12) {
        Signature s(hash);
        QByteArray sig;
        sig = s.create(p12, m_signingPassword);
        return s.verify(sig, m_verifyingPEM).signer().version();
    };

    QCOMPARE(versionOf(m_signingP12), QVersionNumber(6, 12));
    QCOMPARE(versionOf(m_signingPkgidOnlyP12), QVersionNumber(6, 11));
    QCOMPARE(versionOf(m_signingLegacyP12), QVersionNumber(6, 10));
}

void tst_Signature::capabilityLoophole()
{
    // A 6.11 certificate (dev-pkgidonly) enforces the package-id, but - unlike a 6.12 certificate -
    // does not carry application-id/capability/category SANs, so those restrictions are not
    // enforced (the "capability loophole"). The key-usage is still enforced.
    QByteArray hash("foo");
    Signature s(hash);
    QByteArray sig;
    QVERIFY_THROWS_NO_EXCEPTION(sig = s.create(m_signingPkgidOnlyP12, m_signingPassword));

    // the package-id is bound and enforced
    {
        Signature ok(hash);
        ok.requirePackageId(u"test-pkg"_s);
        QVERIFY_THROWS_NO_EXCEPTION(ok.verify(sig, m_verifyingPEM));

        Signature bad(hash);
        bad.requirePackageId(u"other-pkg"_s);
        AM_VERIFY_THROWS_EXCEPTION(u"Package ID mismatch", bad.verify(sig, m_verifyingPEM));
    }

    // application-ids, capabilities and categories are NOT enforced for a 6.11 certificate, even
    // though the certificate carries none of them: any requested value is allowed through
    {
        Signature v(hash);
        v.requireApplicationIds({ u"any-app"_s });
        v.requireCapabilities({ u"any-capability"_s });
        v.requireCategories({ u"any-category"_s });
        QVERIFY_THROWS_NO_EXCEPTION(v.verify(sig, m_verifyingPEM));
    }

    // the key-usage is still enforced
    {
        Signature wrong(hash);
        wrong.requireKeyUsage(Certificate::KeyUsages(Certificate::KeyUsage::DigitalSignature));
        AM_VERIFY_THROWS_EXCEPTION(u"Key usage mismatch", wrong.verify(sig, m_verifyingPEM));
    }
}

void tst_Signature::malformedVersion()
{
    // dev-multiversion carries two "qtam://version/..." SANs, which is malformed: version() must
    // report a null version and both signing and verification must reject it outright.
    QByteArray hash("foo");

    Signature s(hash);
    AM_VERIFY_THROWS_EXCEPTION(u"missing or ambiguous version",
                               s.create(m_signingMultiversionP12, m_signingPassword));
}

void tst_Signature::minimumVersionFloor_data()
{
    QTest::addColumn<QByteArray>("p12");
    QTest::addColumn<QVersionNumber>("floor");
    QTest::addColumn<bool>("shouldVerify");

    // a 6.12 certificate clears any floor up to and including 6.12
    QTest::newRow("6.12 cert, no floor")     << m_signingP12          << QVersionNumber()      << true;
    QTest::newRow("6.12 cert, 6.12 floor")   << m_signingP12          << QVersionNumber(6, 12) << true;
    QTest::newRow("6.12 cert, 6.10 floor")   << m_signingP12          << QVersionNumber(6, 10) << true;
    // a 6.11 certificate clears floors up to 6.11, but is rejected by a 6.12 floor
    QTest::newRow("6.11 cert, no floor")     << m_signingPkgidOnlyP12 << QVersionNumber()      << true;
    QTest::newRow("6.11 cert, 6.10 floor")   << m_signingPkgidOnlyP12 << QVersionNumber(6, 10) << true;
    QTest::newRow("6.11 cert, 6.11 floor")   << m_signingPkgidOnlyP12 << QVersionNumber(6, 11) << true;
    QTest::newRow("6.11 cert, 6.12 floor")   << m_signingPkgidOnlyP12 << QVersionNumber(6, 12) << false;
    // a legacy 6.10 certificate is rejected by any floor at or above 6.11
    QTest::newRow("legacy cert, no floor")   << m_signingLegacyP12    << QVersionNumber()      << true;
    QTest::newRow("legacy cert, 6.10 floor") << m_signingLegacyP12    << QVersionNumber(6, 10) << true;
    QTest::newRow("legacy cert, 6.11 floor") << m_signingLegacyP12    << QVersionNumber(6, 11) << false;
    QTest::newRow("legacy cert, 6.12 floor") << m_signingLegacyP12    << QVersionNumber(6, 12) << false;
}

void tst_Signature::minimumVersionFloor()
{
    QFETCH(QByteArray, p12);
    QFETCH(QVersionNumber, floor);
    QFETCH(bool, shouldVerify);

    QByteArray hash("foo");
    Signature s(hash);
    QByteArray sig;
    QVERIFY_THROWS_NO_EXCEPTION(sig = s.create(p12, m_signingPassword));

    Signature v(hash);
    if (!floor.isNull())
        v.requireMinimumCertificateVersion(floor);

    if (shouldVerify)
        QVERIFY_THROWS_NO_EXCEPTION(v.verify(sig, m_verifyingPEM));
    else
        AM_VERIFY_THROWS_EXCEPTION(u"Certificate version too old", v.verify(sig, m_verifyingPEM));
}

// For app-store certificates the floor is capped at 6.11
void tst_Signature::storeMinimumVersionFloor()
{
    QByteArray hash("foo");
    Signature s(hash);
    QByteArray legacySig;
    QByteArray pkgidOnlySig;
    QVERIFY_THROWS_NO_EXCEPTION(legacySig = s.create(m_signingLegacyP12, m_signingPassword));
    QVERIFY_THROWS_NO_EXCEPTION(pkgidOnlySig = s.create(m_signingPkgidOnlyP12, m_signingPassword));

    Signature v(hash);
    v.requireMinimumCertificateVersion(QVersionNumber(6, 12));
    v.requireKeyUsage(Certificate::KeyUsage::Store);

    // a 6.10 certificate is still too old
    AM_VERIFY_THROWS_EXCEPTION(u"minimum required version is 6.11", v.verify(legacySig, m_verifyingPEM));
    // a 6.11 certificate passes the floor and fails on the (developer) key-usage instead
    AM_VERIFY_THROWS_EXCEPTION(u"Key usage mismatch", v.verify(pkgidOnlySig, m_verifyingPEM));

    // a lower configured floor is not raised
    v.requireMinimumCertificateVersion(QVersionNumber(6, 10));
    QVERIFY_THROWS_NO_EXCEPTION(v.verify(legacySig, m_verifyingPEM));
}

void tst_Signature::maximumVersion_data()
{
    QTest::addColumn<QByteArray>("p12");
    QTest::addColumn<QVersionNumber>("maximum");
    QTest::addColumn<bool>("shouldVerify");

    QTest::newRow("6.12 cert, no maximum")     << m_signingP12          << QVersionNumber()      << true;
    QTest::newRow("6.12 cert, 6.12 maximum")   << m_signingP12          << QVersionNumber(6, 12) << true;
    QTest::newRow("6.12 cert, 6.13 maximum")   << m_signingP12          << QVersionNumber(6, 13) << true;
    QTest::newRow("6.12 cert, 6.11 maximum")   << m_signingP12          << QVersionNumber(6, 11) << false;
    QTest::newRow("6.11 cert, 6.11 maximum")   << m_signingPkgidOnlyP12 << QVersionNumber(6, 11) << true;
    QTest::newRow("6.11 cert, 6.10 maximum")   << m_signingPkgidOnlyP12 << QVersionNumber(6, 10) << false;
    QTest::newRow("legacy cert, 6.10 maximum") << m_signingLegacyP12    << QVersionNumber(6, 10) << true;
}

void tst_Signature::maximumVersion()
{
    QFETCH(QByteArray, p12);
    QFETCH(QVersionNumber, maximum);
    QFETCH(bool, shouldVerify);

    QByteArray hash("foo");
    Signature s(hash);
    QByteArray sig;
    QVERIFY_THROWS_NO_EXCEPTION(sig = s.create(p12, m_signingPassword));

    Signature v(hash);
    if (!maximum.isNull())
        v.requireMaximumCertificateVersion(maximum);

    if (shouldVerify)
        QVERIFY_THROWS_NO_EXCEPTION(v.verify(sig, m_verifyingPEM));
    else
        AM_VERIFY_THROWS_EXCEPTION(u"Certificate version too new", v.verify(sig, m_verifyingPEM));
}

// The maximum does not apply to app-store certificates
void tst_Signature::storeMaximumVersion()
{
    QByteArray hash("foo");
    Signature s(hash);
    QByteArray sig;
    QVERIFY_THROWS_NO_EXCEPTION(sig = s.create(m_signingP12, m_signingPassword));

    Signature v(hash);
    v.requireMaximumCertificateVersion(QVersionNumber(6, 11));
    v.requireKeyUsage(Certificate::KeyUsage::Store);

    // the 6.12 certificate passes the maximum and fails on the (developer) key-usage instead
    AM_VERIFY_THROWS_EXCEPTION(u"Key usage mismatch", v.verify(sig, m_verifyingPEM));
}

QTEST_GUILESS_MAIN(tst_Signature)

#include "tst_signature.moc"

