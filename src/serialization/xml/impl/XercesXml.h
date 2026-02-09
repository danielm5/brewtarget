/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * serialization/xml/impl/XercesXml.h is part of Brewtarget, and is copyright the following authors 2020-2022:
 *   • Matt Young <mfsy@yahoo.com>
 *
 * Brewtarget is free software: you can redistribute it and/or modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later
 * version.
 *
 * Brewtarget is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more
 * details.
 *
 * You should have received a copy of the GNU General Public License along with this program.  If not, see
 * <http://www.gnu.org/licenses/>.
 ╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌*/
#ifndef SERIALIZATION_XML_IMPL_XERCESXML_H
#define SERIALIZATION_XML_IMPL_XERCESXML_H
#pragma once

#include <memory>

#include <QString>
#include <QByteArray>
#include <QTextStream>

#include <xercesc/dom/DOMLSParser.hpp>
#include <xercesc/dom/DOMDocument.hpp>
#include <xercesc/dom/DOMConfiguration.hpp>
#include <xalanc/DOMSupport/DOMSupport.hpp>
#include <xalanc/XalanDOM/XalanNode.hpp>

#include "serialization/xml/XmlCoding.h"
#include "serialization/xml/XmlRecord.h"
#include "serialization/xml/XmlRecordDefinition.h"
#include "serialization/xml/BtDomErrorHandler.h"


class XercesXml {
  std::unique_ptr<xercesc::DOMLSParser> m_parser;
public:

  /**
   * \brief Type definition for a unique pointer to a Xerces DOMDocument.
   *
   * DOMDocumentPtr is a unique pointer to a Xerces DOMDocument. It uses a custom deleter
   * to ensure the DOMDocument is released correctly.
   */
  using DOMDocumentPtr = std::unique_ptr<xercesc::DOMDocument, void(*)(xercesc::DOMDocument *)>;

  /**
   * \brief Constructor - load in the schema(s) we're going to use for validating XML documents.
   *
   * \param schemaResource The XSD schema file to load in.  The expectation is that this has been compiled into the
   *                       app as a Qt resource, so we don't need to bother with a lot of boilerplate error-handling
   *                       for file permissions or file not found etc.
   */
  XercesXml(QString const & schemaResource);

  /**
   * \brief Parses and validates XML file against schema.
   *
   * \param documentData The contents of the XML file, which the caller should already have loaded into memory
   * \param fileName Used only for logging / error message
   * \param domErrorHandler The rules for handling any errors encountered in the file - in particular which errors
   *                        should ignored and whether any adjustment needs to be made to the line numbers where
   *                        errors are found when creating user-readable messages.  (This latter is needed because in
   *                        some encodings, eg BeerXML, we need to modify the in-memory copy of the XML file before
   *                        parsing it.  See comments in the BeerXML-specific files for more details.)
   * \param userMessage Any message that we want the top-level caller to display to the user (either about an error
   *                    or, in the event of success, summarising what was read in) should be appended to this string.
   *
   * \return A valid pointer to the document if file validated OK (including if there were "errors" that we can safely ignore),
   *         or nullptr if there was a problem that means it's not worth trying to read in the data from the file.
   */
  DOMDocumentPtr parseValidateDocument(QByteArray const & documentData,
                                       QString const & fileName,
                                       BtDomErrorHandler & domErrorHandler,
                                       QTextStream & userMessage);

  /**
   * \brief Read data in from a validated & loaded XML file
   *
   * \param domDocument Pointer to the Xerces document created by loading and validating the XML file.  Caller owns
   *                    the Xerces document and is responsible for releasing its resources (after this function
   *                    returns).
   * \param userMessage Any message that we want the top-level caller to display to the user (either about an error
   *                    or, in the event of success, summarising what was read in) should be appended to this.
   *
   * \return true if file validated OK (including if there were "errors" that we can safely ignore)
   *         false if there was a problem that means it's not worth trying to read in the data from the file
   */
  bool loadValidated(xercesc::DOMDocument * domDocument,
                     XmlCoding const & xmlCoding,
                     XmlRecordDefinition const & rootRecordDefinition,
                     QTextStream & userMessage);

private:

  /**
   * \brief Load in the schema(s) we're going to use for validating XML documents.
   *
   *        This is the complicated bit of using Xerces.  Once this is done, remaining usage is pretty
   *        straightforward!
   *
   * \param schemaResource The XSD schema file to load in.  The expectation is that this has been compiled into the
   *                       app as a Qt resource, so we don't need to bother with a lot of boilerplate error-handling
   *                       for file permissions or file not found etc.
   */
  void loadSchema(QString const & schemaResource);

  /**
   * \brief From the supplied record (ie node) in an XML document, load into memory the data it contains, including
   *        any other records nested inside it.
   *
   * \param domSupport
   * \param rootNodeOfRecord
   * \param userMessage Where to append any error messages that we want the user to see on the screen
   *
   * \return \b true if load succeeded, \b false if there was an error
   */
  static bool loadXmlRecordInDb(XmlRecord & xmlRecord,
                                xalanc::DOMSupport & domSupport,
                                xalanc::XalanNode * rootNodeOfRecord,
                                XmlRecordDefinition const & rootRecordDefinition,
                                QTextStream & userMessage);

  /**
   * \brief Load in child records.  It is for derived classes to determine whether and when they have child records to
   *        process (eg Hop records inside a Recipe).  But the algorithm for processing is generic, so we implement it
   *        in this base class.
   */
  [[nodiscard]] static bool loadChildRecordsInDb(XmlRecord & xmlRecord,
                                                 xalanc::DOMSupport & domSupport,
                                                 XmlRecordDefinition::FieldDefinition const & parentFieldDefinition,
                                                 XmlRecordDefinition const & childRecordDefinition,
                                                 std::vector<xalanc::XalanNode *> & nodesForCurrentXPath,
                                                 QTextStream & userMessage);

  /**
   * \brief Extract the settings of the supplied DOMConfiguration into a string that we can log for debugging purposes.
   *        Typically you get back a lot of parameters (50) so they are broken out onto separate lines.
   */
  static QString getParameterSettings(xercesc::DOMConfiguration & domConfiguration);

  /**
   * \brief Helper to create a DOMDocumentPtr from a raw xercesc::DOMDocument pointer.  This ensures the
   *        custom deleter is set up correctly so that the DOMDocument will be released when the unique_ptr
   *        goes out of scope.
   */
  static DOMDocumentPtr makeDocumentPtr(xercesc::DOMDocument * doc = nullptr) {
    return DOMDocumentPtr{doc, [](xercesc::DOMDocument * p) { if (p) { p->release(); } }};
  }
};

#endif