/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * serialization/xml/XmlCoding.cpp is part of Brewtarget, and is copyright the following authors 2020-2022:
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
#include "serialization/xml/XmlCoding.h"

#include <QDebug>
#include <QFile>

#include "utils/ImportRecordCount.h"
#include "serialization/xml/impl/XercesXml.h"

//
//                              ***************************************************
//                              * General note about XML libraries and frameworks *
//                              ***************************************************
//
// Frustratingly, although Qt has support for XML parsing, it would not be wise to use it for dealing with XML Schemas.
// In mid-2019, in release 5.13, Qt deprecated its "XML Patterns" package which included QXmlSchema etc, and the
// package was removed from Qt in the Qt6.0 release of December 2020.  It's not entirely clear why these features are
// being dropped, though, it's conceivable it may be related to the fact that some of the other Qt XML classes are not
// standards-compliant (see https://www.qt.io/blog/parsing-xml-with-qt-updates-for-qt-6) and Qt have decided to offer a
// slimmed-down but standards-compliant support for XML via QXmlStreamReader and QXmlStreamWriter.
//
// For those who want to manipulate XML schemas (or, for that matter, use standards-compliant DOM or SAX APIs for
// accessing XML documents), the official advice from Qt's developers seems simply to be (according to
// https://forum.qt.io/topic/102834/proper-successor-for-qxmlschemavalidator/6) to use another library.  For now, we've
// decided to use Apache Xerces as it's mature, open-source, cross-platform, widely-used and AFAICT reasonably complete
// and up-to-date with standards.  (We might at some point also want to look at CodeSynthesis XSD, which is built on top
// of Xerces and adds some extra features, but seems to be somewhat less widely used than Xerces.)
//
// Once we have a document loaded in and validated via Xerces, it is then almost free to bring in the companion Apache
// Xalan library which allows us to parse XPath expressions.  (Xalan has much superior XPath implementation to Xerces.)
//
// The documentation for Xerces is not bad, but, in places, it seems to assume the reader has deep knowledge not only
// of various different XML API standards but also of the history of their evolution - in particular when faced with
// several similar but different classes/methods that ostensibly do more-or-less the same thing.  This is not entirely
// surprising given that (per https://xerces.apache.org/xerces-c/api-3.html) Xerces is implementing several different
// specifications:
//  • Xerces-C++ SAX implements the SAX 1.0/2.0 specification
//  • Xerces-C++ DOM imlements:
//    ‣ W3C DOM Level 1 Specification
//    ‣ W3C DOM Level 2 Core Specification
//    ‣ W3C DOM Level 2 Traversal and Range Specification
//    ‣ W3C DOM Level 3.0 Core Specification
//    ‣ W3C DOM Level 3.0 Load and Save Specification
// And, of course, the DOM specifications in particular are intentionally quite broad because DOM is a
// programming-language-neutral API specification for APIs for accessing both XML and HTML documents.
//
// All of this mostly does not prevent you doing things as you can just copy-and-paste example code, and if you hit a
// problem there's a good chance you can find how someone else already solved it by searching on Stackoverflow etc.
// Nonetheless, you do sometimes need to do a bit of research to understand what's going on and what your options are.
// We try to include such explanations in comments, which is partly why they are a bit more substantial than in some
// other areas of the code base.
//
// Like Xerces, Xalan is pretty tried-and-tested, but there's a bit more of a learning curve as the documentation isn't
// quite as good as that of Xerces.  Fortunately, a lot of the basics are very similar to Xerces and we're not actually
// using a huge number of different function calls.
//


//
// Private implementation class for XmlCoding
//
class XmlCoding::impl {
public:

   /**
    * Constructor
    */
   impl(XmlCoding & self,
        QString const name,
        QString const schemaResource,
        XmlRecordDefinition const & rootRecordDefinition) :
      m_self{self},
      m_name{name},
      m_schemaResource{schemaResource},
      m_rootRecordDefinition{rootRecordDefinition} {
      // empty constructor body
   }

   /**
    * Destructor
    */
   ~impl() = default;

   /**
    * \brief Validate XML file against schema, then call other functions to load its contents and store them in the DB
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
    * \return true if file validated OK (including if there were "errors" that we can safely ignore)
    *         false if there was a problem that means it's not worth trying to read in the data from the file
    */
   bool validateLoadAndStoreInDb(QByteArray const & documentData,
                                 QString const & fileName,
                                 BtDomErrorHandler & domErrorHandler,
                                 QTextStream & userMessage) {
      // Parse and valildate with Xerces and Xalan implementation
      XercesXml xercesXml{m_schemaResource};
      auto documentPtr = xercesXml.parseValidateDocument(documentData, fileName, domErrorHandler, userMessage);

      // If document is null, either there was a fatal error during parsing/validation, or there were validation errors
      // that we could not ignore.  In either case, we should not try to read in the data.
      if (!documentPtr) {
         return false;
      }

      // If we reach this point, the document is valid and we can proceed to load it into the database.
      return xercesXml.loadValidated(documentPtr.get(), m_self, m_rootRecordDefinition, userMessage);
   }

   // =========================================== Member variables for impl ============================================
   XmlCoding & m_self;
   QString const m_name;
   QString const m_schemaResource;
   XmlRecordDefinition const & m_rootRecordDefinition;
};

///////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

XmlCoding::XmlCoding(QString const name,
                     QString const schemaResource,
                     XmlRecordDefinition const & rootRecordDefinition) :
   pimpl{std::make_unique<impl>(*this, name, schemaResource, rootRecordDefinition)} {
   // As a general rule, it's not helpful to try to log anything in this constructor as the object will be created
   // before logging has been initialised.
   return;
}

// See https://herbsutter.com/gotw/_100/ for why we need to explicitly define the destructor here (and not in the header file)
XmlCoding::~XmlCoding() = default;

bool XmlCoding::validateLoadAndStoreInDb(QByteArray const & documentData,
                                         QString const & fileName,
                                         BtDomErrorHandler & domErrorHandler,
                                         QTextStream & userMessage) const {
   return this->pimpl->validateLoadAndStoreInDb(documentData, fileName, domErrorHandler, userMessage);
}
