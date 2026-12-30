#include <iconv.h>
#include <libxml/HTMLparser.h>
#include <libxml/c14n.h>
#include <libxml/parser.h>
#include <libxml/relaxng.h>
#include <libxml/tree.h>
#include <libxml/xinclude.h>
#include <libxml/xmlreader.h>
#include <libxml/xmlschemas.h>
#include <libxml/xmlversion.h>
#include <libxml/xmlwriter.h>
#include <libxml/xpath.h>
#include <libxml/xpathInternals.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

static int g_pass = 0;
static int g_fail = 0;

static void check(int ok, const char *name) {
    if (ok) {
        g_pass++;
    } else {
        g_fail++;
        printf("FAIL [XML2]: %s\n", name);
        fflush(stdout);
    }
}

typedef struct {
    int elements;
    int chars;
} sax_state_t;

static void sax_start_elem(void *ctx, const xmlChar *name, const xmlChar **attrs) {
    (void)name; (void)attrs;
    ((sax_state_t *)ctx)->elements++;
}

static void sax_characters(void *ctx, const xmlChar *ch, int len) {
    (void)ch;
    if (len > 0) ((sax_state_t *)ctx)->chars += len;
}

int main(void) {
    LIBXML_TEST_VERSION
    printf("[XML2] version=%s\n", xmlParserVersion);
    check(xmlParserVersion && strncmp(xmlParserVersion, "213", 3) == 0, "libxml2 version 2.13.x");

    /* 1. DOM parse + namespace + serialize */
    const char *xml =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
        "<a:root xmlns:a=\"urn:amiga:test\">"
        "  <a:item id=\"1\">AmigaOS</a:item>"
        "  <a:item id=\"2\">68060</a:item>"
        "</a:root>";
    xmlDocPtr doc = xmlReadMemory(xml, (int)strlen(xml), "test.xml", NULL, 0);
    check(doc != NULL, "DOM xmlReadMemory");

    xmlChar *dump = NULL;
    int dlen = 0;
    if (doc) xmlDocDumpMemory(doc, &dump, &dlen);
    check(dump && dlen > 0 && strstr((const char *)dump, "AmigaOS") != NULL, "DOM xmlDocDumpMemory");
    xmlFree(dump);

    /* 2. XPath with namespace */
    xmlXPathContextPtr xctx = doc ? xmlXPathNewContext(doc) : NULL;
    int xp_ok = 0;
    if (xctx) {
        xmlXPathRegisterNs(xctx, BAD_CAST "a", BAD_CAST "urn:amiga:test");
        xmlXPathObjectPtr xobj = xmlXPathEvalExpression(BAD_CAST "//a:item[@id='2']/text()", xctx);
        if (xobj && xobj->nodesetval && xobj->nodesetval->nodeNr == 1) {
            xmlChar *val = xmlNodeGetContent(xobj->nodesetval->nodeTab[0]);
            xp_ok = (val && strcmp((const char *)val, "68060") == 0);
            xmlFree(val);
        }
        if (xobj) xmlXPathFreeObject(xobj);
        xmlXPathFreeContext(xctx);
    }
    check(xp_ok, "XPath namespace query");

    /* 3. C14N canonicalization */
    xmlChar *c14n = NULL;
    int c14n_len = doc ? xmlC14NDocDumpMemory(doc, NULL, XML_C14N_1_0, NULL, 0, &c14n) : -1;
    check(c14n_len > 0 && c14n && strstr((const char *)c14n, "<a:root") != NULL, "C14N canonicalization");
    xmlFree(c14n);
    if (doc) xmlFreeDoc(doc);

    /* 4. SAX2 streaming parser */
    xmlSAXHandler sax;
    memset(&sax, 0, sizeof(sax));
    sax.initialized = XML_SAX2_MAGIC;
    sax.startElement = sax_start_elem;
    sax.characters = sax_characters;
    sax_state_t sst = {0, 0};
    int sret = xmlSAXUserParseMemory(&sax, &sst, xml, (int)strlen(xml));
    check(sret == 0 && sst.elements == 3 && sst.chars > 0, "SAX2 parser");

    /* 5. XmlTextReader */
    xmlTextReaderPtr rdr = xmlReaderForMemory(xml, (int)strlen(xml), "rdr.xml", NULL, 0);
    int rcount = 0;
    while (rdr && xmlTextReaderRead(rdr) == 1) {
        if (xmlTextReaderNodeType(rdr) == XML_READER_TYPE_ELEMENT) rcount++;
    }
    if (rdr) xmlFreeTextReader(rdr);
    check(rcount == 3, "XmlTextReader");

    /* 6. XmlTextWriter */
    xmlBufferPtr wbuf = xmlBufferCreate();
    xmlTextWriterPtr w = xmlNewTextWriterMemory(wbuf, 0);
    int wok = w &&
        xmlTextWriterStartDocument(w, NULL, "UTF-8", NULL) >= 0 &&
        xmlTextWriterStartElement(w, BAD_CAST "cfg") >= 0 &&
        xmlTextWriterWriteAttribute(w, BAD_CAST "k", BAD_CAST "v") >= 0 &&
        xmlTextWriterWriteElement(w, BAD_CAST "n", BAD_CAST "42") >= 0 &&
        xmlTextWriterEndElement(w) >= 0 &&
        xmlTextWriterEndDocument(w) >= 0;
    if (w) xmlFreeTextWriter(w);
    check(wok && strstr((const char *)wbuf->content, "<n>42</n>") != NULL, "XmlTextWriter");
    xmlBufferFree(wbuf);

    /* 7. HTML parser */
    const char *html = "<html><body><h1>Title</h1><p>Para<br>End</p></body></html>";
    htmlDocPtr hdoc = htmlReadMemory(html, (int)strlen(html), "t.html", NULL, HTML_PARSE_NOERROR | HTML_PARSE_NOWARNING);
    xmlXPathContextPtr hctx = hdoc ? xmlXPathNewContext(hdoc) : NULL;
    int hok = 0;
    if (hctx) {
        xmlXPathObjectPtr ho = xmlXPathEvalExpression(BAD_CAST "string(//h1)", hctx);
        hok = (ho && ho->stringval && strcmp((const char *)ho->stringval, "Title") == 0);
        if (ho) xmlXPathFreeObject(ho);
        xmlXPathFreeContext(hctx);
    }
    if (hdoc) xmlFreeDoc(hdoc);
    check(hok, "HTML parser + XPath");

    /* 8. XSD Schema validation */
    const char *xsd =
        "<xs:schema xmlns:xs=\"http://www.w3.org/2001/XMLSchema\">"
        "  <xs:element name=\"msg\">"
        "    <xs:complexType><xs:sequence>"
        "      <xs:element name=\"text\" type=\"xs:string\"/>"
        "    </xs:sequence></xs:complexType>"
        "  </xs:element>"
        "</xs:schema>";
    const char *good_xml = "<msg><text>ok</text></msg>";
    const char *bad_xml  = "<msg><wrong>no</wrong></msg>";
    xmlDocPtr sdoc = xmlReadMemory(xsd, (int)strlen(xsd), "s.xsd", NULL, 0);
    xmlSchemaParserCtxtPtr spc = xmlSchemaNewDocParserCtxt(sdoc);
    xmlSchemaPtr schema = spc ? xmlSchemaParse(spc) : NULL;
    xmlSchemaValidCtxtPtr svc = schema ? xmlSchemaNewValidCtxt(schema) : NULL;
    xmlDocPtr gdoc = xmlReadMemory(good_xml, (int)strlen(good_xml), "g.xml", NULL, 0);
    xmlDocPtr bdoc = xmlReadMemory(bad_xml, (int)strlen(bad_xml), "b.xml", NULL, 0);
    int xsd_ok = svc && xmlSchemaValidateDoc(svc, gdoc) == 0 && xmlSchemaValidateDoc(svc, bdoc) != 0;
    check(xsd_ok, "XSD Schema validation");
    if (bdoc) xmlFreeDoc(bdoc);
    if (gdoc) xmlFreeDoc(gdoc);
    if (svc) xmlSchemaFreeValidCtxt(svc);
    if (schema) xmlSchemaFree(schema);
    if (spc) xmlSchemaFreeParserCtxt(spc);
    if (sdoc) xmlFreeDoc(sdoc);

    /* 9. RelaxNG validation */
    const char *rng =
        "<element name=\"msg\" xmlns=\"http://relaxng.org/ns/structure/1.0\">"
        "  <element name=\"text\"><text/></element>"
        "</element>";
    xmlRelaxNGParserCtxtPtr rpc = xmlRelaxNGNewMemParserCtxt(rng, (int)strlen(rng));
    xmlRelaxNGPtr rschema = rpc ? xmlRelaxNGParse(rpc) : NULL;
    xmlRelaxNGValidCtxtPtr rvc = rschema ? xmlRelaxNGNewValidCtxt(rschema) : NULL;
    gdoc = xmlReadMemory(good_xml, (int)strlen(good_xml), "g.xml", NULL, 0);
    bdoc = xmlReadMemory(bad_xml, (int)strlen(bad_xml), "b.xml", NULL, 0);
    int rng_ok = rvc && xmlRelaxNGValidateDoc(rvc, gdoc) == 0 && xmlRelaxNGValidateDoc(rvc, bdoc) != 0;
    check(rng_ok, "RelaxNG validation");
    if (bdoc) xmlFreeDoc(bdoc);
    if (gdoc) xmlFreeDoc(gdoc);
    if (rvc) xmlRelaxNGFreeValidCtxt(rvc);
    if (rschema) xmlRelaxNGFree(rschema);
    if (rpc) xmlRelaxNGFreeParserCtxt(rpc);

    /* 10. XInclude */
    FILE *incf = fopen("/tmp/xml_inc.xml", "wb");
    if (incf) { fputs("<included>XINC_OK</included>", incf); fclose(incf); }
    const char *xinc_xml = "<top xmlns:xi=\"http://www.w3.org/2001/XInclude\"><xi:include href=\"/tmp/xml_inc.xml\"/></top>";
    xmlDocPtr xidoc = xmlReadMemory(xinc_xml, (int)strlen(xinc_xml), "/tmp/top.xml", NULL, 0);
    int xi_n = xidoc ? xmlXIncludeProcess(xidoc) : -1;
    xmlChar *xid = NULL; int xil = 0;
    if (xidoc) xmlDocDumpMemory(xidoc, &xid, &xil);
    check(xi_n >= 1 && xid && strstr((const char *)xid, "XINC_OK") != NULL, "XInclude");
    xmlFree(xid);
    if (xidoc) xmlFreeDoc(xidoc);
    remove("/tmp/xml_inc.xml");

    /* 11. gzip-compressed XML read via zlib integration */
    gzFile gf = gzopen("/tmp/test_xml.xml.gz", "wb");
    if (gf) { gzwrite(gf, good_xml, (unsigned int)strlen(good_xml)); gzclose(gf); }
    xmlDocPtr gzdoc = xmlReadFile("/tmp/test_xml.xml.gz", NULL, 0);
    xmlNodePtr root = gzdoc ? xmlDocGetRootElement(gzdoc) : NULL;
    check(root && strcmp((const char *)root->name, "msg") == 0, "gzip XML read (zlib)");
    if (gzdoc) xmlFreeDoc(gzdoc);
    remove("/tmp/test_xml.xml.gz");

    /* 12. UTF-8 <-> ISO-8859-1 via glibc iconv */
    iconv_t cd = iconv_open("ISO-8859-1", "UTF-8");
    int ic_ok = 0;
    if (cd != (iconv_t)-1) {
        char inbuf[] = "caf\xC3\xA9";
        char outbuf[16] = {0};
        char *ip = inbuf, *op = outbuf;
        size_t ileft = strlen(inbuf), oleft = sizeof(outbuf);
        size_t res = iconv(cd, &ip, &ileft, &op, &oleft);
        ic_ok = (res != (size_t)-1 && ileft == 0 && (unsigned char)outbuf[3] == 0xE9);
        iconv_close(cd);
    }
    check(ic_ok, "UTF-8 -> ISO-8859-1 iconv");

    xmlCleanupParser();
    printf("[XML2-TEST] SUMMARY: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
