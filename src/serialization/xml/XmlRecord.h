/*╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌
 * serialization/xml/XmlRecord.h is part of Brewtarget, and is copyright the following authors 2020-2023:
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
#ifndef SERIALIZATION_XML_XMLRECORD_H
#define SERIALIZATION_XML_XMLRECORD_H
#pragma once

#include <vector>

#include <QTextStream>
#include <QVector>

#include "serialization/xml/XmlRecordDefinition.h"
#include "serialization/SerializationRecord.h"
#include "utils/ImportRecordCount.h"
#include "utils/TypeLookup.h"

class XmlCoding;


/**
 * \brief This class and its derived classes represent a record in an XML document.  See comment in xml/XmlCoding.h for
 *        more detail.
 *
 *        Note that one structural difference between \c XmlRecord and \c JsonRecord is that, in the former we only pass
 *        underlying (ie Xalan) record data in when we are reading from XML, not when we are writing, so the parameter
 *        is on the \c load function, not the constructor.  Maybe one day we could rejig the XML so it works more like
 *        the Json code, or, more likely, we'll just leave it alone once everything is working.
 */
class XmlRecord : public SerializationRecord<XmlRecord, XmlCoding, XmlRecordDefinition> {
public:

   /**
    * \brief Constructor
    * \param recordName The name of the outer tag around this type of record, eg "RECIPE" for a "<RECIPE>...</RECIPE>"
    *                   record in BeerXML.
    * \param xmlCoding An \b XmlCoding object representing the XML Coding we are using (eg BeerXML 1.0).  This is what
    *                  we'll need to look up how to handle nested records inside this one.
    * \param fieldDefinitions A list of fields we expect to find in this record (other fields will be ignored) and how
    *                         to parse them.
    * \param typeLookup The \c TypeLookup object that, amongst other things allows us to tell whether Qt properties on
    *                   this object type are "optional" (ie wrapped in \c std::optional)
    * \param namedEntityClassName The class name of the \c NamedEntity to which this record relates, or empty string if
    *                             there is none
    */
   XmlRecord(XmlCoding           const & xmlCoding,
             XmlRecordDefinition const & recordDefinition);

   // Need a virtual destructor as we have virtual member functions
   virtual ~XmlRecord();

   // We expose in the public interface things we need to construct the record
   // from XML. These things were protected in the base class SerializationRecord.
   // Thus, this isn't great design at this time. I will think how to improve this later.
   // The main purpose of removing the load code from this class is to make it
   // independent of the XML library we use, and to keep all XML-specific code in
   // the encapsulated in a single place.

   virtual SerializationRecordDefinition const & recordDefinition() const override;

   NamedParameterBundle const & namedParameterBundle() const {
      return m_namedParameterBundle;
   }

   NamedParameterBundle & namedParameterBundle() {
      return m_namedParameterBundle;
   }

   void constructNamedEntity() override {
      return SerializationRecord::constructNamedEntity();
   }

   using ChildRecordSet = typename SerializationRecord::ChildRecordSet;

   std::vector<ChildRecordSet> const & childRecordSets() const {
      return m_childRecordSets;
   }

   std::vector<ChildRecordSet> & childRecordSets() {
      return m_childRecordSets;
   }

   XmlCoding const & coding() const {
      return m_coding;
   }

   /**
    * \brief Export to XML
    * \param namedEntityToExport The object that we want to export to XML
    * \param out Where to write the XML
    * \param includeRecordNameTags Normally this should be \c true but, when we're writing a sub-record as though it
    *                              were part of the main records (eg RecipeAdditionHop::hop) then we don't want its
    *                              fields to be enclosed in another tag pair
    * \param indentLevel Current number of indents to put before each opening tag (default 1)
    * \param indentString String to use for each indent (default two spaces)
    */
   void toXml(NamedEntity const & namedEntityToExport,
              QTextStream & out,
              bool const includeRecordNameTags,
              int indentLevel = 1,
              char const * const indentString = "  ") const;

protected:
   /**
    * \brief Called by \c toXml to write out any fields that are themselves records.
    *        Subclasses should provide the obvious recursive implementation.
    * \param fieldDefinition Which of the fields we're trying to export.  It will be of type \c XmlRecord::Record
    * \param subRecord A suitably constructed subclass of \c XmlRecord that can do the export.  (Note that because
    *                  exporting to XML is const on \c XmlRecord, we only need one of these even if there are multiple
    *                  records to export.)
    * \param namedEntityToExport The object containing (or referencing) the data we want to export to XML
    * \param out Where to write the XML
    */
   virtual void subRecordToXml(XmlRecordDefinition::FieldDefinition const & fieldDefinition,
                               XmlRecord const & subRecord,
                               NamedEntity const & namedEntityToExport,
                               QTextStream & out,
                               int indentLevel,
                               char const * const indentString) const;

   /**
    * \brief Writes a comment to the XML output when there is no contained record to output (to make it explicit that
    *        the omission was not by accident.
    */
   void writeNone(XmlRecord const & subRecord,
                  NamedEntity const & namedEntityToExport,
                  QTextStream & out,
                  int indentLevel,
                  char const * const indentString) const;
};

#endif
