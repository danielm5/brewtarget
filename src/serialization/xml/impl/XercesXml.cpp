/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * serialization/xml/impl/XercesXml.cpp is part of Brewtarget, and is copyright the following authors 2020-2022:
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
 ╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌*/
#include "serialization/xml/impl/XercesXml.h"

#include <QDebug>
#include <QFile>

#include <xercesc/dom/DOMImplementation.hpp>
#include <xercesc/dom/DOMImplementationRegistry.hpp>
#include <xercesc/framework/MemBufInputSource.hpp>
#include <xercesc/framework/Wrapper4InputSource.hpp>
#include <xercesc/sax/SAXException.hpp>

#include <xalanc/XercesParserLiaison/XercesParserLiaison.hpp>
#include <xalanc/XercesParserLiaison/XercesDOMSupport.hpp>
#include <xalanc/DOMSupport/DOMSupport.hpp>
#include <xalanc/XalanDOM/XalanDocument.hpp>
#include <xalanc/XalanDOM/XalanNode.hpp>
#include <xalanc/XalanDOM/XalanNodeList.hpp>
#include <xalanc/XPath/XPathEvaluator.hpp>
#include <xalanc/XPath/NodeRefList.hpp>

#include "serialization/xml/impl/XQString.h"
#include "serialization/xml/XmlRecord.h"


//
// Variables and constant definitions that we need only in this file
//
namespace {
  // See https://apache.github.io/xalan-c/api/XalanNode_8hpp_source.html for possible indexes into this array
  char const * const XALAN_NODE_TYPES[] {
    "UNKNOWN_NODE",                 // = 0,
    "ELEMENT_NODE",                 // = 1,
    "ATTRIBUTE_NODE",               // = 2,
    "TEXT_NODE",                    // = 3,
    "CDATA_SECTION_NODE",           // = 4,
    "ENTITY_REFERENCE_NODE",        // = 5,
    "ENTITY_NODE",                  // = 6,
    "PROCESSING_INSTRUCTION_NODE",  // = 7,
    "COMMENT_NODE",                 // = 8,
    "DOCUMENT_NODE",                // = 9,
    "DOCUMENT_TYPE_NODE",           // = 10,
    "DOCUMENT_FRAGMENT_NODE",       // = 11,
    "NOTATION_NODE",                // = 12
    "UNRECOGNISED!"
  };

  xalanc::XalanDOMChar const * getXalanString(QString const & str)
  {
    return reinterpret_cast<xalanc::XalanDOMChar const *>(str.data());
  }
}

XercesXml::XercesXml(QString const & schemaResource) : m_parser{} {
  this->loadSchema(schemaResource);
}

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
void XercesXml::loadSchema(QString const & schemaResource) {
  //
  // See https://stackoverflow.com/questions/52275608/xerces-c-validate-xml-with-hardcoded-xsd and
  // http://www.codesynthesis.com/~boris/blog/2010/03/15/validating-external-schemas-xerces-cxx/ (plus linked
  // public-domain example code) for advice about using fixed application-determined XSDs rather than trying to pull
  // them off the internet on the fly.
  //
  // The mysterious "features" parameter that we need to pass in to DOMImplementationRegistry::getDOMImplementation()
  // come from W3C DOM specifications - see eg:
  //  • https://www.w3.org/TR/DOM-Level-3-Core/introduction.html#ID-Conformance
  //  • https://www.w3.org/TR/DOM-Level-2-Core/#introduction-ID-Conformance
  // According to https://c-dev.xerces.apache.narkive.com/yF69tsO8/list-of-dom-implementation-features, Xerces
  // implements the following features and levels thereof:
  //  • "XML"
  //  • "1.0"
  //  • "2.0"
  //  • "3.0"
  //  • "Traversal"
  //  • "Core"
  //  • "Range"
  //  • "LS" = Load and Save  (which means I think implements the "platform- and language-neutral interface" interface
  //                           defined in DOM Level 3 (https://www.w3.org/TR/2004/REC-DOM-Level-3-LS-20040407/)
  // In practice, since we are not extending Xerces (eg to parse other SGML-derived languages), I'm not sure how much
  // it matters what features we request.  (The xercesc::DOMImplementation class inherits from
  // xercesc::DOMImplementationLS for instance.)  Most of the easily-found example code seems to use "LS" (or
  // sometimes "Range") but this is perhaps because "LS" is the shortest!
  //
  XQString const features("LS");
  xercesc::DOMImplementation * domImplementation = xercesc::DOMImplementationRegistry::getDOMImplementation(features.getXercesString());

  //
  // According to https://xerces.apache.org/xerces-c/program-dom-3.html, DOMLSParser is a new interface introduced by
  // the W3C DOM Level 3.0 Load and Save Specification.  DOMLSParser provides the "Load" interface for parsing XML
  // documents and building the corresponding DOM document tree from various input sources.  AIUI from
  // https://markmail.org/message/5ztcgzgb5a7ldys3, DOMLSParser supersedes XercesDOMParser (which is nonetheless still
  // available to use).
  //
  // The second parameter here is, per https://xerces.apache.org/xerces-c/apiDocs-3/classDOMImplementationLS.html,
  // set to null "to create a DOMLSParser for any kind of schema types (i.e. the DOMLSParser will be free to use
  // any schema found)".  (The description goes on to say you "must" use the value
  // "http://www.w3.org/2001/XMLSchema" for W3C XML Schema [XML Schema Part 1], but I think this actually just
  // means you _can_ do that _if_ you want to restrict schema types to XML Schemas (as opposed to DTDs or some
  // other schema language).   Since we completely control the schemas we're using, there seems little benefit in
  // trying to specify such restrictions here.
  //
  this->m_parser.reset(
      domImplementation->createLSParser(xercesc::DOMImplementationLS::MODE_SYNCHRONOUS,
                                                nullptr  /*,
                                                xercesc::XMLPlatformUtils::fgMemoryManager, .:TBD:. Shall we reenable the grammar pool stuff?
                                                &this->grammarPool*/));

  //
  // See https://xerces.apache.org/xerces-c/program-dom-3.html for full details of these config options
  //
  // Note that, although each parameter is defined by a string name (eg "comments"), the name must be passed in as
  // a UTF-16 string.  To make this easy/efficient, Xerces has predefined all the names as suitable UTF-16 strings.
  // Thus, to set the "comments" parameter, you pass in xercesc::XMLUni::fgDOMComments, which is just a pointer to
  // a predefined UTF-16 string saying "comments".  The link above has both, but not every documentation page does.
  //
  // Note too that some of these parameters are defined by the W3C DOM Level 3 standard, and some are Xerces
  // extensions to that standard.  The latter have long names that begin with "http://apache.org/xml/features/",
  // but the names of the predefined string constants are the same format as the features defined in the standard,
  // so, for example, you pass in xercesc::XMLUni::fgXercesHandleMultipleImports to reference the UTF-16 version
  // of "http://apache.org/xml/features/validation/schema/handle-multiple-imports".
  //
  // There seems to be a subset of config options that have their own direct setters.  Eg the feature
  // "http://apache.org/xml/features/schema/ignore-annotations" can also be controlled by setIgnoreAnnotations().
  // AFAICT this is just convenience.  For consistency, we use the setParameter() call for all the features we turn
  // on or off.
  //
  // Finally, be aware that some parameter settings from the DOM standard are not supported, but there is no return
  // code from setParameter() to tell you this.  (You would have to call canSetParameter() first.)  So, for
  // example, setting "namespace-declarations" (aka fgDOMNamespaceDeclarations) to false will not immediately break
  // anything but will cause a subsequent error of "implementation does not support the requested type of object or
  // operation" when you, say, try to parse a document.
  //
  xercesc::DOMConfiguration * config = this->m_parser->getDomConfig();

  // "comments" - false = Discard Comment nodes in document
  config->setParameter(xercesc::XMLUni::fgDOMComments, false);

  // "datatype-normalization" - true = Let validation process do datatype normalization
  config->setParameter(xercesc::XMLUni::fgDOMDatatypeNormalization, true);

  // "entities" - false = Do not create EntityReference nodes
  config->setParameter(xercesc::XMLUni::fgDOMEntities, false);

  // "namespaces"
  // true = Perform Namespace processing
  //        NB: This must be turned on if "http://apache.org/xml/features/validation/schema" is enabled.  (It's a
  //        logical requirement, given that schemas need to use namespaces, but it's worth remembering because the
  //        errors that you get trying to use schemas without namespace processing enabled are pretty cryptic!)
  config->setParameter(xercesc::XMLUni::fgDOMNamespaces, true);

  // "whitespace-in-element-content" - false = Do not include ignorable whitespace in DOM tree
  config->setParameter(xercesc::XMLUni::fgDOMElementContentWhitespace, false);

  // "validation" - true = Report all validation errors
  config->setParameter(xercesc::XMLUni::fgDOMValidate, true);

  // "http://apache.org/xml/features/validation/schema"
  // true = Enable parser's schema support
  //        NB: If set to true, namespace processing must also be turned on.
  config->setParameter(xercesc::XMLUni::fgXercesSchema, true);

  // "http://apache.org/xml/features/validation/schema-full-checking"
  // false = Disable full schema constraint checking.
  //         (Setting this to true would merely check the schema grammar itself for additional errors that are
  //         time-consuming or memory intensive to perform.  Given that we know in advance all the schemas we are
  //         going to use, this is something only to enable in dev when tweaking one or more of those schemas.)
  config->setParameter(xercesc::XMLUni::fgXercesSchemaFullChecking, false);

  // "http://apache.org/xml/features/validation/schema/handle-multiple-imports"
  // true = During schema validation allow multiple schemas with the same namespace to be imported
  config->setParameter(xercesc::XMLUni::fgXercesHandleMultipleImports, true);

  // "http://apache.org/xml/features/validation/cache-grammarFromParse"
  // true = Cache the grammar in the pool for re-use in subsequent parses
//      config->setParameter(xercesc::XMLUni::fgXercesCacheGrammarFromParse, true);

  // "http://apache.org/xml/features/dom-has-psvi-info"
  // true = Enable storing of Post-Schema-Validation Infoset (PSVI) information in element and attribute nodes.
  // AIUI this would allow us to get, for a given node in an XML document, the corresponding info from the XSD
  // against which the XML document was validated - eg via xercesc::DOMPSVITypeInfo, as shown here:
  // https://stackoverflow.com/questions/34878419/integrate-schema-metatdata-during-xml-parsing-with-xerces-c.
  // However, need to do some more investigation about whether it is possible to access this sort of low-level
  // Xerces functionality from Xalan.
  config->setParameter(xercesc::XMLUni::fgXercesDOMHasPSVIInfo, true);

  BtDomErrorHandler domErrorHandler;
  config->setParameter(xercesc::XMLUni::fgDOMErrorHandler, &domErrorHandler);

  QFile schemaFile(schemaResource);
  if (!schemaFile.open(QIODevice::ReadOnly)) {
      // This should pretty much never happen, as we're loading from a QResource compiled into the binary rather
      // than reading from the file system at run-time.
      qCritical() <<
        Q_FUNC_INFO << "Could not open schema file resource " << schemaFile.fileName() << " for reading";
      throw std::runtime_error("Could not open schema file resource");
  }

  QByteArray schemaData = schemaFile.readAll();
  qDebug() <<
      Q_FUNC_INFO << "Schema file " << schemaFile.fileName() << ": " << schemaData.length() << " bytes";

  // Don't want qDebug to escape newlines, as there will be lots in the list of parameter settings, hence
  // ".noquote()" here.
  qDebug().noquote() <<
      Q_FUNC_INFO << "Settings for reading schema file " << schemaFile.fileName() << ": " <<
      getParameterSettings(*config);

  // The third parameter is just a name for the object.  It's not used by Xerces, but does show up in error
  // messages (as the URI of the error location), so we use the file name as something vaguely helpful to show
  // there.
  QByteArray schemaFileNameAsCString = schemaFile.fileName().toLocal8Bit();
  xercesc::MemBufInputSource schemaAsInputSource{reinterpret_cast<const XMLByte *>(schemaData.constData()),
                                                  static_cast<XMLSize_t>(schemaData.length()),
                                                  schemaFileNameAsCString};

  xercesc::Wrapper4InputSource schemaAsDOMLSInput{&schemaAsInputSource, false};

  // Load the schema and cache its grammar (third parameter = true does the latter)
  // The returned preparsed schema grammar object (SchemaGrammar or DTDGrammar) is owned by the parser and should
  // not be deleted by the user.
  // Strictly, we should try/catch this for SAXException, XMLException. DOMException.  However, we are not
  // expecting any of these because we are parsing our own XSD file that is compiled into the program binary.
  xercesc::Grammar * grammar = this->m_parser->loadGrammar(&schemaAsDOMLSInput,
                                                          xercesc::Grammar::SchemaGrammarType,
                                                          true);
  if (!grammar) {
      // As above, this shouldn't happen "in production" as it's our own schema file, so we should make it parseable
      qCritical() << Q_FUNC_INFO << "Unable to parse schema " << schemaFile.fileName();
      throw std::runtime_error("Unable to parse schema -- see log file for more details");
  }

  if (domErrorHandler.failed()) {
      qCritical() << Q_FUNC_INFO << "Error parsing schema " << schemaFile.fileName();
      throw std::runtime_error("Error parsing schema -- see log file for more details");
  }

  xercesc::Grammar * rootGrammar = this->m_parser->getRootGrammar();

  qDebug() <<
      Q_FUNC_INFO << "Schema " << schemaFile.fileName() << " loaded OK.  Grammar:" << grammar << ", root grammar:" <<
      rootGrammar;

  // "http://apache.org/xml/features/validation/use-cachedGrammarInParse"
  // true = Use cached grammar if it exists in the pool
  config->setParameter(xercesc::XMLUni::fgXercesUseCachedGrammarInParse, true);

  // "http://apache.org/xml/features/validating/load-schema"
  // false = Don't load the schema if it wasn't found in the grammar pool, ie don't load schemas from any other
  //         source (e.g., from XML document's xsi:schemaLocation attributes).
  config->setParameter(xercesc::XMLUni::fgXercesLoadSchema, false);

  // "http://apache.org/xml/features/dom/user-adopts-DOMDocument"
  // true = The caller will adopt the DOMDocument that is returned from the parse method and thus is responsible to
  //        call xercesc::DOMDocument::release() to release the associated memory. The parser will not release it.
  //        The ownership is transferred from the parser to the caller.
  //
  // The reason for setting this to true is that we reuse the parser, so we don't want to wait until its destructor
  // is called for all the DOMDocument objects to be released.
  config->setParameter(xercesc::XMLUni::fgXercesUserAdoptsDOMDocument, true);
}

XercesXml::DOMDocumentPtr XercesXml::parseValidateDocument(QByteArray const & documentData,
                                                           QString const & fileName,
                                                           BtDomErrorHandler & domErrorHandler,
                                                           QTextStream & userMessage) {
  Q_ASSERT_X(this->m_parser, "XercesXml::validateLoadAndStoreInDb", "Parser not initialised");

  // See https://www.codesynthesis.com/pipermail/xsd-users/2010-April/002805.html for list of all exceptions Xerces
  // can throw.
  try {
      // Probably not 100% necessary to lock the pool against modifications, as we're not planning any after start-up, but...
      //this->grammarPool.lockPool();

      /// TBD probably need to lock other things here ///


      xercesc::DOMConfiguration * config = this->m_parser->getDomConfig();
      config->setParameter(xercesc::XMLUni::fgDOMErrorHandler, &domErrorHandler);

      // Don't want qDebug to escape newlines, as there will be lots in the list of parameter settings, hence
      // ".noquote()" here.
      qDebug().noquote() <<
        Q_FUNC_INFO << "Settings for reading input " << fileName << ": " << getParameterSettings(*config);

      QByteArray fileNameAsCString = fileName.toLocal8Bit();

      // Per comment above, third parameter is just a name for the object, which will show up in error messages.
      // File name seems sensible.
      xercesc::MemBufInputSource documentAsInputSource{reinterpret_cast<const XMLByte *>(documentData.constData()),
                                                      static_cast<XMLSize_t>(documentData.length()),
                                                      fileNameAsCString.constData()};

      xercesc::Wrapper4InputSource documentAsDOMLSInput{&documentAsInputSource, false};

      // The DOMDocument object returned by parse() is owned by the caller (us) because we have set the
      // parameter `fgXercesUserAdoptsDOMDocument` to true. We must therefore call its release() method when
      // we're finished with it to avoid a memory leak. We use a custom deleter in a unique_ptr to ensure
      // this happens even if we exit the function via an exception.
      DOMDocumentPtr domDocumentPtr = makeDocumentPtr(this->m_parser->parse(&documentAsDOMLSInput));

      bool parsedOk = !domErrorHandler.failed();
      qDebug() << Q_FUNC_INFO << "Parse of input file " << fileName << (parsedOk ? "succeeded" : "FAILED");

      if (!parsedOk) {
        userMessage << domErrorHandler.getlastError();
        return makeDocumentPtr(); // Return null pointer on error
      }

      if (nullptr == domDocumentPtr) {
        //
        // This really should never happen.  Xerces is only supposed to return null from parse() if it in
        // asynchronous mode (which it shouldn't be).
        //
        qCritical() << Q_FUNC_INFO << "Got null pointer back from document parse!";
        userMessage << QObject::tr("Internal Error! (Document parse returned null pointer.)");
        return makeDocumentPtr(); // Return null pointer on error
      }

      // If we got this far, the validation has succeeded
      return domDocumentPtr;

  } catch(const std::exception& se) {
      qCritical() << Q_FUNC_INFO << "Caught std::exception: " << se.what();
      userMessage << "Caught std::exception: " << se.what();
  } catch (const xercesc::XMLException & xe) {
      unsigned int lineNumberOfError = domErrorHandler.correctErrorLine(xe.getSrcLine());
      qCritical() <<
        Q_FUNC_INFO << "Caught xerces::XMLException at line " << lineNumberOfError << ": " <<
        XQString(xe.getType()) << ": " << XQString(xe.getMessage());
      userMessage <<
        "XMLException at line " << lineNumberOfError << ": " << XQString(xe.getType())  << ": " <<
        XQString(xe.getMessage());
  } catch (const xercesc::DOMException & de) {
      qCritical() <<
        Q_FUNC_INFO << "Caught xerces::DOMException #" << de.code << ": " << XQString(de.getMessage());
      userMessage << "DOMException #" << de.code << ": " << XQString(de.getMessage());
  } catch (const xercesc::SAXException & se) {
      qCritical() <<
        Q_FUNC_INFO << "Caught xerces::SAXException: " << XQString(se.getMessage());

      userMessage << "SAXException: " << XQString(se.getMessage());
  }
  //
  // If we reach here it's because we caught an exception
  //
  return makeDocumentPtr(); // Return null pointer on error
}

bool XercesXml::loadValidated(xercesc::DOMDocument * domDocument,
                              XmlCoding const & xmlCoding,
                              XmlRecordDefinition const & rootRecordDefinition,
                              QTextStream & userMessage) {
  //
  // Some of the initial things we're doing here are just as easy to do in Xerces, but it's easiest to start
  // with the document when we switch over to Xalan (rather than some node inside it).
  //
  xalanc::XercesParserLiaison xalanXercesLiaison;
  xalanc::XercesDOMSupport domSupport(xalanXercesLiaison);

  xalanc::XalanDocument * xalanDocument {xalanXercesLiaison.createDocument(domDocument)};

  //
  // One way to get the root node in Xerces would be:
  //    xercesc::DOMNodeList * listOfRootNodes =
  //       domDocument->getElementsByTagName(XQString("BEER_XML").getXercesString());
  //    xercesc::DOMNode * rootNode = listOfRootNodes->item(0); // 0 is the first node
  //
  xalanc::XalanNode * rootNode = xalanDocument->getFirstChild();
  if (nullptr == rootNode) {
      qCritical() << Q_FUNC_INFO << "Couldn't find any nodes in the document!";
      userMessage << QObject::tr("Contents of file were not readable");
      return false;
  }
  XQString firstChildName{rootNode->getNodeName()};
  if (firstChildName != "BEER_XML") {
      qCritical() <<
        Q_FUNC_INFO << "First node in document was not the one we inserted!  Found " << firstChildName <<
        "instead of BEER_XML";
      userMessage << QObject::tr("Could not understand file format");
      return false;
  }

  XQString rootNodeName{rootNode->getNodeName()};
  qDebug() << Q_FUNC_INFO << "Processing root node: " << rootNodeName;

  //
  // Look at the root object first
  //
  XmlRecord rootRecord{xmlCoding, rootRecordDefinition};
  qDebug() <<
      Q_FUNC_INFO << "Looking at field definitions of root element (" << rootRecordDefinition.m_recordName << ")";

  ImportRecordCount stats;

  if (!loadXmlRecordInDb(rootRecord,
                         domSupport,
                         rootNode,
                         rootRecordDefinition,
                         userMessage)) {
    return false;
  }

  // At the root level, Succeeded and FoundDuplicate are both OK return values.  It's only Failed that indicates an
  // error (rather than in info) message for the user in userMessage.
  if (XmlRecord::ProcessingResult::Failed == rootRecord.normaliseAndStoreInDb(nullptr, userMessage, stats)) {
    return false;
  }

  // Everything went OK - unless we found no content to read.
  // Summarise what we read in into the message displayed on-screen to the user, and return false if no content,
  // true otherwise
  return stats.writeToUserMessage(userMessage);
}

bool XercesXml::loadXmlRecordInDb(XmlRecord & xmlRecord,
                                  xalanc::DOMSupport & domSupport,
                                  xalanc::XalanNode * rootNodeOfRecord,
                                  XmlRecordDefinition const & rootRecordDefinition,
                                  QTextStream & userMessage) {
   xalanc::XPathEvaluator xPathEvaluator;
   //
   // Loop through all the fields that we know/care about.  Anything else is intentionally ignored.  (We won't know
   // what to do with it, and, if it weren't allowed to be there, it would have generated an error at XSD parsing.)
   //
   // Note that it's a coding error if there are no fields in the record definition.  (This usually means a template
   // specialisation was omitted in serialization/xml/BeerXml.cpp.)
   //
   qDebug() <<
      Q_FUNC_INFO << "Examining" << rootRecordDefinition.fieldDefinitions.size() << "field definitions for" <<
      rootRecordDefinition.m_recordName;
   Q_ASSERT(rootRecordDefinition.fieldDefinitions.size() > 0);
   for (auto & fieldDefinition : rootRecordDefinition.fieldDefinitions) {
      //
      // NB: If we don't find a node, there's nothing for us to do.  The XSD parsing should already flagged up an error
      // if there are missing _required_ fields or if string fields that are present are not allowed to be blank.  (See
      // comments in BeerXml.xsd for why it is, in practice, plausible and acceptable for some "required" text fields
      // to be empty/blank.)
      //
      // Equally, although we only look for nodes we know about, some of these we won't use.  If there is no property
      // name/path in our field definition then it's a field we neither read nor write.  We'll parse it but we won't try
      // to pass it to the object we're creating.  But there are some fields that are "write only", such as IBU on
      // Recipe.  These have a property name in the field definition, so they will be written out in XmlRecord::toXml,
      // but the relevant object constructor ignores them when they appear in a NamedParameterBundle.  (In the case of
      // IBU on Recipe, this is because it is a calculated value.  It is helpful to some users to export it in the XML,
      // but there is no point trying to read it in from XML as the value would get overwritten by our own calculated
      // one.)
      //
      // We're not expecting multiple instances of simple fields (strings, numbers, etc) and XSD parsing should mostly
      // have flagged up errors if there were any present.  But it is often valid to have multiple child records (eg
      // Hops inside a Recipe).
      //

      //
      // If the current field is using the "Base Record" trick (described in serialization/json/JsonRecordDefinition.h)
      // we will have an empty xPath.  Xalan will crash if we ask it to follow an empty xPath, so we need to manually
      // do the no-op navigation (ie pretend that the current XML record is actually a child of itself for the purposes
      // of reading in a new object in our model.
      //
      // There's a bit of extra faffing around here because the XalanC "native" type `xalanc::NodeRefList` is, to all
      // intents and purposes, read-only outside of the XalanC library (eg here in our code).  We need it as an output
      // from xalanc::XPathEvaluator::selectNodeList, but, once we have it populated, it's better to copy its contents
      // into std::vector and use that.
      //
      std::vector<xalanc::XalanNode *> nodesForCurrentXPath;
      if (fieldDefinition.xPath.isEmpty()) {
         // We mark ourselves as our child - something we assert we should only be doing in the case of a Record field
         // type.  (Even then, it's only in certain cases.)
         Q_ASSERT(std::holds_alternative<XmlRecordDefinition const *>(fieldDefinition.valueDecoder));
         nodesForCurrentXPath.push_back(rootNodeOfRecord);
      } else {
         xalanc::NodeRefList tempNodesForCurrentXPath;
         xPathEvaluator.selectNodeList(tempNodesForCurrentXPath,
                                       domSupport,
                                       rootNodeOfRecord,
                                       getXalanString(fieldDefinition.xPath));
         for (xalanc::NodeRefList::size_type ii = 0; ii < tempNodesForCurrentXPath.getLength(); ++ii) {
            nodesForCurrentXPath.push_back(tempNodesForCurrentXPath.item(ii));
         }
      }
      auto numChildNodes = nodesForCurrentXPath.size();
      // Normally keep this log statement commented out otherwise it generates too many lines in the log file
//      qDebug() << Q_FUNC_INFO << "Found" << numChildNodes << "node(s) for " << fieldDefinition.xPath;
      if (XmlRecordDefinition::FieldType::Record        == fieldDefinition.type ||
          XmlRecordDefinition::FieldType::ListOfRecords == fieldDefinition.type) {
         //
         // Depending on the context, it may or may not be valid to have multiple children of this type of record (eg
         // a Recipe might have multiple Hops but it only has one Equipment).  We don't really have to worry about that
         // here though as any rules should have been enforced in the XSD.
         //
         Q_ASSERT(std::holds_alternative<XmlRecordDefinition const *>(fieldDefinition.valueDecoder));
         Q_ASSERT(std::get              <XmlRecordDefinition const *>(fieldDefinition.valueDecoder));
         XmlRecordDefinition const & childRecordDefinition{
            *std::get<XmlRecordDefinition const *>(fieldDefinition.valueDecoder)
         };
         if (!loadChildRecordsInDb(xmlRecord,
                                   domSupport,
                                   fieldDefinition,
                                   childRecordDefinition,
                                   nodesForCurrentXPath,
                                   userMessage)) {
            return false;
         }
      } else if (numChildNodes > 0) {
         //
         // If the field we're looking at is not a record, so the XSD should mostly have enforced no duplicates.  If
         // there are any though, we'll ignore them.
         //
         if (numChildNodes > 1) {
            qWarning() <<
               Q_FUNC_INFO << numChildNodes << " nodes found with path " << fieldDefinition.xPath << ".  Taking value "
               "only of the first one.";
         }
         xalanc::XalanNode * fieldContainerNode = nodesForCurrentXPath.at(0);

         // Normally the node for the tag will be type ELEMENT_NODE and will not have a value in and of itself.
         // To get the "contents", we need to look at the value of the child node, which, for strings and numbers etc,
         // should be type TEXT_NODE (and name "#text").
         XQString fieldName{fieldContainerNode->getNodeName()};
         xalanc::XalanNodeList const * fieldContents = fieldContainerNode->getChildNodes();
         int numChildrenOfContainerNode = fieldContents->getLength();
         // Normally keep this log statement commented out otherwise it generates too many lines in the log file
         qDebug() <<
            Q_FUNC_INFO << "Node " << fieldDefinition.xPath << "(" << fieldName << ":" <<
            XALAN_NODE_TYPES[fieldContainerNode->getNodeType()] << ") has " <<
            numChildrenOfContainerNode << " children";
         if (0 == numChildrenOfContainerNode) {
            // Normally keep this log statement commented out otherwise it generates too many lines in the log file
//            qDebug() << Q_FUNC_INFO << "Empty!";
         } else {
            {
               //
               // The field is not a sub-record, so it must be something simple (a string, number, boolean or enum)
               //
               if (numChildrenOfContainerNode > 1) {
                  // This is probably a coding error, as it would mean the XML node had child nodes, rather than just
                  // text content, which should have already generated an error during XSD validation.
                  qWarning() <<
                     Q_FUNC_INFO << "Node " << fieldDefinition.xPath << " has " <<
                     numChildrenOfContainerNode << " children.  Taking value only of the first one.";
               }
               xalanc::XalanNode * valueNode = fieldContents->item(0);
               XQString value(valueNode->getNodeValue());
               // Normally keep this log statement commented out otherwise it generates too many lines in the log file
//               qDebug() << Q_FUNC_INFO << "Value " << value;

               bool parsedValueOk = false;
               QVariant parsedValue;

               // A field should have an enumMapping if and only if it's of type Enum
               // Anything else is a coding error at the caller
               Q_ASSERT((XmlRecordDefinition::FieldType::Enum == fieldDefinition.type) ==
                        std::holds_alternative<EnumStringMapping const *>(fieldDefinition.valueDecoder));

               // Same applies for a unit field
               Q_ASSERT((XmlRecordDefinition::FieldType::Unit == fieldDefinition.type) ==
                        std::holds_alternative<Measurement::UnitStringMapping const *>(fieldDefinition.valueDecoder));

               //
               // We're going to need to know whether this field is "optional" in our internal data model.  If it is,
               // then, for whatever underlying type T it is, we need the parsedValue QVariant to hold std::optional<T>
               // instead of just T.
               //
               // (Note we can't do this mapping inside NamedParameterBundle, as we don't have the type information
               // there.  We could conceivably do it in the constructors that take a NamedParameterBundle parameter, but
               // I think it gets messy to have different types there than on the QProperty setters.  It's not much
               // overhead to do things here IMHO.)
               //
               // Note that:
               //    - propertyName is not actually a property name when fieldType is RequiredConstant
               //    - when propertyName is not set, there is nothing to look up (because this is a field we don't
               //      support, usually an "Extension tag")
               //
               bool const propertyIsOptional {
                  (fieldDefinition.type == XmlRecordDefinition::FieldType::RequiredConstant ||
                   fieldDefinition.propertyPath.isNull()) ?
                     false :
                     fieldDefinition.propertyPath.getTypeInfo(*rootRecordDefinition.m_typeLookup).isOptional()
               };

               // Normally keep this log statement commented out otherwise it generates too many lines in the log file
               qDebug() << Q_FUNC_INFO << "Value " << value << "; optional=" << (propertyIsOptional ? "true" : "false");

               switch (fieldDefinition.type) {

                  case XmlRecordDefinition::FieldType::Bool:
                     // Unlike other XML documents, boolean fields in BeerXML are caps, so we have to accommodate that
                     if (value.toLower() == "true") {
                        parsedValue = Optional::variantFromRaw(true, propertyIsOptional);
                        parsedValueOk = true;
                     } else if (value.toLower() == "false") {
                        parsedValue = Optional::variantFromRaw(false, propertyIsOptional);
                        parsedValueOk = true;
                     } else {
                        // This is almost certainly a coding error, as we should have already validated that the field
                        // via XSD parsing.
                        qWarning() <<
                           Q_FUNC_INFO << "Ignoring " << rootRecordDefinition.m_namedEntityClassName << " node " <<
                           fieldDefinition.xPath << "=" << value << " as could not be parsed as BOOLEAN";
                     }
                     break;

                  case XmlRecordDefinition::FieldType::Int:
                     {
                        // QString's toInt method will report success/failure of parsing straight back into our flag
                        auto const rawValue = value.toInt(&parsedValueOk);
                        parsedValue = Optional::variantFromRaw(rawValue, propertyIsOptional);
                        if (!parsedValueOk) {
                           // This is almost certainly a coding error, as we should have already validated the field via
                           // XSD parsing.
                           qWarning() <<
                              Q_FUNC_INFO << "Ignoring " << rootRecordDefinition.m_namedEntityClassName << " node " <<
                              fieldDefinition.xPath << "=" << value << " as could not be parsed as integer";
                        }
                     }
                     break;

                  case XmlRecordDefinition::FieldType::UInt:
                     {
                        // QString's toUInt method will report success/failure of parsing straight back into our flag
                        auto const rawValue = value.toUInt(&parsedValueOk);
                        parsedValue = Optional::variantFromRaw(rawValue, propertyIsOptional);
                        if (!parsedValueOk) {
                           // This is almost certainly a coding error, as we should have already validated the field via
                           // XSD parsing.
                           qWarning() <<
                              Q_FUNC_INFO << "Ignoring " << rootRecordDefinition.m_namedEntityClassName << " node " <<
                              fieldDefinition.xPath << "=" << value << " as could not be parsed as unsigned integer";
                        }
                     }
                     break;

                  case XmlRecordDefinition::FieldType::Double:
                     {
                        // QString's toDouble method will report success/failure of parsing straight back into our flag
                        auto rawValue = value.toDouble(&parsedValueOk);
                        if (!parsedValueOk) {
                           //
                           // Although it is not explicitly stated in the BeerXML 1.0 standard, it is clear from the
                           // sample files downloadable from www.beerxml.com that some "ignorable" percentage and
                           // decimal values can be specified as "-".  I haven't found a straightforward way to filter
                           // or transform these during XSD validation.  Nor, as yet, do I know whether it's possible
                           // from a xalanc::XalanNode to get back to the Post-Schema-Validation Infoset (PSVI)
                           // information in Xerces that might allow us to examine the XSD rules applied to the current
                           // node.
                           //
                           // For the moment, we assume that, if a "-" didn't get filtered out by XSD then it's allowed
                           // and should be interpreted as NULL (or 0.0 if the property is not optional in our model).
                           //
                           qInfo() <<
                              Q_FUNC_INFO << "Treating " << rootRecordDefinition.m_namedEntityClassName <<
                              " node " << fieldDefinition.xPath << "=" << value << " as" <<
                              (propertyIsOptional ? "NULL" : "0.0");
                           parsedValueOk = true;
                           if (propertyIsOptional) {
                              parsedValue = QVariant::fromValue<std::optional<double>>(std::nullopt);
                           } else {
                              parsedValue = QVariant::fromValue<double>(0.0);
                           }
                        } else {
                           parsedValue = Optional::variantFromRaw(rawValue, propertyIsOptional);
                        }
                     }
                     break;

                  case XmlRecordDefinition::FieldType::Date:
                     {
                        //
                        // Extra braces here as we have a variable (date) that is only used in this case of the switch,
                        // so we need to restrict its scope, otherwise the compiler will complain about the variable
                        // initialisation being "jumped over" in the other case labels.
                        //
                        // Dates are a bit annoying because, in some cases, fields are not restricted to using the One
                        // True Date Format™ (aka ISO 8601).  Eg, in the BeerXML 1.0 standard, for the DATE field of a
                        // Recipe, it merely says 'Date brewed in a easily recognizable format such as “3 Dec 04”', yet
                        // internally we want to store this as a date rather than just a text field.
                        //
                        // So, we make several attempts to parse a date, using various different "standard" encodings.
                        // There is a risk that certain formats are ambiguous - eg 01/04/2021 is 4 January 2021 in
                        // the USA, but 1 April 2021 in most of the rest of the world (except the enlightened countries
                        // that use the One True Date Format) - but there is little we can do about this.
                        //
                        // Start by trying ISO 8601, which is the most logical format :-)
                        //
                        QDate date = QDate::fromString(value, Qt::ISODate);
                        parsedValueOk = date.isValid();
                        if (!parsedValueOk) {
                           // If not ISO 8601, try RFC 2822 Internet Message Format, which is horrible because it
                           // assumes everyone speaks English, but (a) widely used and (b) unambiguous
                           date = QDate::fromString(value, Qt::RFC2822Date);
                           parsedValueOk = date.isValid();
                        }
                        if (!parsedValueOk) {
                           // Next we'll try Qt's "default" date format, which is good for display but not for file
                           // interchange, as it's locale-specific
                           date = QDate::fromString(value, Qt::TextDate);
                           parsedValueOk = date.isValid();
                        }
                        if (!parsedValueOk) {
                           // Now we're rolling our own formats.  See https://doc.qt.io/qt-5/qdate.html for details of
                           // the codes in the format strings.
                           //
                           // Try USA / Philippines numeric format next, though NB this could mis-parse some
                           // non-USA-format dates per example above.  (Historically we assumed USA format dates before
                           // non-USA-format ones, so we're retaining existing behaviour by trying things in this
                           // order.)
                           date = QDate::fromString(value, "M/d/yyyy");
                           parsedValueOk = date.isValid();
                        }
                        if (!parsedValueOk) {
                           // Now try the numeric version that is widely used outside the USA & the Philippines
                           date = QDate::fromString(value, "d/M/yyyy");
                           parsedValueOk = date.isValid();
                        }
                        if (!parsedValueOk) {
                           // Now try the numeric version that is widely used outside the USA & the Philippines
                           date = QDate::fromString(value, "d/M/yyyy");
                           parsedValueOk = date.isValid();
                        }
                        if (!parsedValueOk) {
                           // Now try the example "easily recognizable" format from the BeerXML 1.0 standard.
                           //
                           // Of course, this is a horrible format because it is not Y2K compliant.  So the actual date
                           // we store may be out by 100 years.  Hopefully the user will notice and correct this, and
                           // then if we export we can use a non-ambiguous format.
                           date = QDate::fromString(value, "d MMM yy");
                           parsedValueOk = date.isValid();
                        }
                        // .:TBD:. Maybe we could try some more formats here
                        parsedValue = Optional::variantFromRaw(date, propertyIsOptional);
                     }
                     if (!parsedValueOk) {
                        // This is almost certainly a coding error, as we should have already validated the field via
                        // XSD parsing.
                        qWarning() <<
                           Q_FUNC_INFO << "Ignoring " << rootRecordDefinition.m_namedEntityClassName << " node " <<
                           fieldDefinition.xPath << "=" << value << " as could not be parsed as ISO 8601 date";
                     }
                     break;

                  case XmlRecordDefinition::FieldType::Enum:
                     // It's definitely a coding error if there is no stringToEnum mapping for a field declared as Enum!
                     Q_ASSERT(std::holds_alternative<EnumStringMapping const *>(fieldDefinition.valueDecoder));
                     Q_ASSERT(std::get              <EnumStringMapping const *>(fieldDefinition.valueDecoder));
                     {
                        auto match =
                           std::get<EnumStringMapping const *>(fieldDefinition.valueDecoder)->stringToEnumAsInt(value);
                        if (!match) {
                           // This is probably a coding error as the XSD parsing should already have verified that the
                           // contents of the node are one of the expected values.
                           qWarning() <<
                              Q_FUNC_INFO << "Ignoring " << rootRecordDefinition.m_namedEntityClassName << " node " <<
                              fieldDefinition.xPath << "=" << value << " as value not recognised";
                        } else {
                           auto const rawValue = match.value();
                           parsedValue = Optional::variantFromRaw(rawValue, propertyIsOptional);
                           parsedValueOk = true;
                        }
                     }
                     break;

                  case XmlRecordDefinition::FieldType::Unit:
                     // It's definitely a coding error if there is no mapping for a field declared as Unit
                     Q_ASSERT(std::holds_alternative<Measurement::UnitStringMapping const *>(fieldDefinition.valueDecoder));
                     Q_ASSERT(std::get              <Measurement::UnitStringMapping const *>(fieldDefinition.valueDecoder));
                     {
                        auto const unitMapping =
                           std::get<Measurement::UnitStringMapping const *>(fieldDefinition.valueDecoder);
                        auto match = unitMapping->stringToObjectAddress(value);
                        if (!match) {
                           // This is probably a coding error as the XSD parsing should already have verified that the
                           // contents of the node are one of the expected values.
                           qWarning() <<
                              Q_FUNC_INFO << "Ignoring " << rootRecordDefinition.m_namedEntityClassName << " node " <<
                              fieldDefinition.xPath << "=" << value << " as value not recognised";
                        } else {
                           // We don't currently support Qt Properties holding optional Unit
                           Q_ASSERT(!propertyIsOptional);
                           // parsedValue = Optional::variantFromRaw(match, propertyIsOptional);
                           parsedValue = QVariant::fromValue<Measurement::Unit const *>(match);
                           parsedValueOk = true;
                        }
                     }
                     break;

                  case XmlRecordDefinition::FieldType::RequiredConstant:
                     //
                     // This is a field that is required to be in the XML, but whose value we don't need (and for which
                     // we always write a constant value on output).  At the moment it's only needed for the VERSION tag
                     // in BeerXML.
                     //
                     // Note that, because we abuse the propertyName field to hold the default value (ie what we write
                     // out), we can't carry on to normal processing below.  So jump straight to processing the next
                     // node in the loop (via continue).
                     //
                     // Normally keep this log statement commented out otherwise it generates too many lines in the log file
//                     qDebug() <<
//                        Q_FUNC_INFO << "Skipping " << this->m_recordDefinition.m_namedEntityClassName << " node " <<
//                        fieldDefinition.xPath << "=" << value << "(" << fieldDefinition.propertyPath.asXPath() <<
//                        ") as not useful";
                     continue; // NB: _NOT_break here.  We want to jump straight to the next run through the for loop.

                  // By default we assume it's a string
                  case XmlRecordDefinition::FieldType::String:
                  default:
                     {
                        if (fieldDefinition.type != XmlRecordDefinition::FieldType::String) {
                           // This is almost certainly a coding error in this class as we should be able to parse all the
                           // types callers need us to.
                           qWarning() <<
                              Q_FUNC_INFO << "Treating " << rootRecordDefinition.m_namedEntityClassName << " node " <<
                              fieldDefinition.xPath << "=" << value << " as string because did not recognise requested "
                              "parse type " << static_cast<int>(fieldDefinition.type);
                        }
                        auto const rawValue = static_cast<QString>(value);
                        parsedValue = Optional::variantFromRaw(rawValue, propertyIsOptional);
                        parsedValueOk = true;
                     }
                     break;
               }

               // Normally keep this log statement commented out otherwise it generates too many lines in the log file
               qDebug() <<
                  Q_FUNC_INFO << "parsedValue:" << parsedValue << "; parsedValueOk:" << parsedValueOk <<
                  "; fieldDefinition.propertyPath:" << fieldDefinition.propertyPath;

               //
               // What we do if we couldn't parse the value depends.  If it was a value that we didn't need to set on
               // the supplied Hop/Yeast/Recipe/Etc object, then we can just ignore the problem and carry on processing.
               // But, if this was a field we were expecting to use, then it's a problem that we couldn't parse it and
               // we should bail.
               //
               if (!parsedValueOk && !fieldDefinition.propertyPath.isNull()) {
                  userMessage <<
                     "Could not parse " << rootRecordDefinition.m_namedEntityClassName << " node " <<
                     fieldDefinition.xPath << "=" << value << " into " << fieldDefinition.propertyPath.asXPath();
                  return false;
               }

               //
               // So we've either parsed the value OK or we don't need it (or both)
               //
               // If we do need it, we now store the value
               //
               if (!fieldDefinition.propertyPath.isNull()) {
                  xmlRecord.namedParameterBundle().insert(fieldDefinition.propertyPath, parsedValue);
               }
            }
         }
      }
   }

   //
   // For everything but the root record, we now construct a suitable object (Hop, Recipe, etc) from the
   // NamedParameterBundle (which will be empty for the root record).
   //
   // Note that this will not construct sub-objects for non-trivial property paths in m_namedParameterBundle (eg
   // {PropertyNames::Recipe::boil, PropertyNames::Boil::boilTime_mins}).  This is handled in subclass implementation of
   // normaliseAndStoreInDb, eg XmlRecipeRecord::normaliseAndStoreInDb, (and is part of why we retain
   // m_namedParameterBundle).
   //
   if (!xmlRecord.namedParameterBundle().isEmpty()) {
      // Normally keep this log statement commented out otherwise it generates too many lines in the log file
      qDebug().noquote() <<
         Q_FUNC_INFO << "Constructing " << rootRecordDefinition.m_namedEntityClassName << " from " <<
         xmlRecord.namedParameterBundle();

      xmlRecord.constructNamedEntity();
   }

   return true;
}

bool XercesXml::loadChildRecordsInDb(XmlRecord & xmlRecord,
                                     xalanc::DOMSupport & domSupport,
                                     XmlRecordDefinition::FieldDefinition const & parentFieldDefinition,
                                     XmlRecordDefinition const & childRecordDefinition,
                                     std::vector<xalanc::XalanNode *> & nodesForCurrentXPath,
                                     QTextStream & userMessage) {
   //
   // This is where we have one or more substantive records of a particular type inside the one we are
   // reading - eg some Hops inside a Recipe.  So we need to loop though these "child" records and read
   // each one in with an XmlRecord object of the relevant type.
   //
   // Note an advantage of using XPaths means we can just "see through" any grouping or containing nodes.
   // For instance, in BeerXML, inside a <RECIPE>...</RECIPE> record there will be a <HOPS>...</HOPS>
   // "record set" node containing the <HOP>...</HOP> record(s) for this recipe, but we can just say in our
   // this->fieldDefinitions that we want the "HOPS/HOP" nodes inside a "RECIPE" and thus skip straight to
   // having a list of all the <HOP>...</HOP> nodes without having to explicitly parse the <HOPS>...</HOPS>
   // node.
   //
   auto& childRecordSets = xmlRecord.childRecordSets();
   auto constructorWrapper = childRecordDefinition.xmlRecordConstructorWrapper;
   childRecordSets.push_back(XmlRecord::ChildRecordSet{&parentFieldDefinition, {}});
   qDebug() <<
      Q_FUNC_INFO << "childRecordDefinition" << childRecordDefinition << ". m_childRecordSets for" <<
      xmlRecord.recordDefinition() << "has" << childRecordSets.size() << "entries";
   XmlRecord::ChildRecordSet & childRecordSet = childRecordSets.back();
   for (xalanc::XalanNode * childRecordNode : nodesForCurrentXPath) {
      //
      // It's a coding error if we don't recognise the type of node that we've been configured (via
      // this->fieldDefinitions) to read in.  Again, an advantage of using XPaths is that we just
      // automatically ignore nodes we're not looking for.  Eg, imagine, in a BeerXML file, there's the
      // following:
      //    <RECIPE>
      //    ...
      //       <HOPS>
      //          <FOO>...</FOO>
      //          <BAR>...</BAR>
      //          <HOP>...</HOP>
      //       </HOPS>...
      //    ...
      //    </RECIPE>
      // Requesting the HOPS/HOP subpath of RECIPE will not return FOO or BAR
      //
      XQString childRecordName{childRecordNode->getNodeName()};
      // Normally keep this log statement commented out otherwise it generates too many lines in the log file
//      qDebug() << Q_FUNC_INFO << childRecordName;

      std::unique_ptr<XmlRecord> childRecord{
         constructorWrapper(xmlRecord.coding(), childRecordDefinition)
      };

      //
      // The return value of xalanc::XalanNode::getIndex() doesn't have an instantly obvious direct meaning, but AFAICT
      // higher values are for nodes that were later in the input file, so useful to log.
      //
      qDebug() <<
         Q_FUNC_INFO << "Loading child record" << childRecordName << "with index" << childRecordNode->getIndex() <<
         "for" << childRecordDefinition.m_namedEntityClassName;
      if (!loadXmlRecordInDb(*childRecord, domSupport, childRecordNode, childRecordDefinition, userMessage)) {
         return false;
      }
      childRecordSet.records.push_back(std::move(childRecord));
      qDebug() <<
         Q_FUNC_INFO << childRecordDefinition << ": childRecordSet" << *childRecordSet.parentFieldDefinition <<
         "now holds" << childRecordSet.records.size() << "record(s)";
   }

   return true;
}

/**
 * \brief Extract the settings of the supplied DOMConfiguration into a string that we can log for debugging purposes.
 *        Typically you get back a lot of parameters (50) so they are broken out onto separate lines.
 */
QString XercesXml::getParameterSettings(xercesc::DOMConfiguration & domConfiguration) {
  QString settings;
  QTextStream settingsAsStream(&settings);
  xercesc::DOMStringList const * parameterNames = domConfiguration.getParameterNames();
  if (parameterNames) {
      int const numberOfParameters = parameterNames->getLength();
      settingsAsStream << numberOfParameters << " parameters:\n";
      for (int ii = 0; ii < numberOfParameters; ++ii) {
        if (ii != 0) {
            settingsAsStream << ";\n";
        }
        XMLCh const * currentParameter = parameterNames->item(ii);
        if (currentParameter) {
            settingsAsStream << "   #" << ii << ": " << XQString(currentParameter) << " = ";
            try {
              void const * parameterValue = domConfiguration.getParameter(currentParameter);
              // Depending on the parameter, its value is either a boolean (0 or 1) or a real pointer to something
              if (0 == parameterValue) {
                  // We can't infer just from the value whether this is a pointer or a boolean
                  settingsAsStream << "unset (false)";
              } else if (reinterpret_cast<void const *>(1) == parameterValue) {
                  // Must be a boolean
                  settingsAsStream << "set (true)";
              } else {
                  // It's a pointer to something, but it's beyond the scope of this function to know what
                  settingsAsStream << "set (to " << parameterValue << ")";
              }
            } catch (const xercesc::DOMException & de) {
              // Yes, you really can generate an exception just by trying to read a config parameter. Sigh.
              settingsAsStream << "Unreadable! (xerces::DOMException #" << de.code << ": " << XQString(de.getMessage()) << ")";
            }

        } else {
            settingsAsStream << "(Parameter " << ii << " not set!)";
        }
      }
  } else {
      settingsAsStream << "None!";
  }

  settingsAsStream.flush();
  return settings;
}
