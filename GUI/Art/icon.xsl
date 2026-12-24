<?xml version="1.0"?>
<!-- A device icon ready to render at $size pixels: the base shape its
     <use> names (a file and the id "base" in it), with that file's shared
     definitions, then the icon's own drawing, all in 36 px icon units. -->
<xsl:stylesheet version="1.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform"
                xmlns:svg="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink">
  <xsl:param name="size" select="36"/>
  <xsl:output method="xml" indent="no"/>

  <xsl:template match="/svg:svg">
    <xsl:variable name="ref" select="svg:use[contains(@xlink:href, '.svg#')]"/>
    <xsl:if test="count($ref) != 1">
      <xsl:message terminate="yes">An icon draws one base shape from another file</xsl:message>
    </xsl:if>
    <xsl:variable name="file" select="document(substring-before($ref/@xlink:href, '#'), $ref)/svg:svg"/>
    <xsl:variable name="id" select="substring-after($ref/@xlink:href, '#')"/>
    <xsl:if test="not($file//*[@id = $id])">
      <xsl:message terminate="yes">No base <xsl:value-of select="$ref/@xlink:href"/></xsl:message>
    </xsl:if>
    <svg:svg viewBox="0 0 36 36" width="{$size}" height="{$size}">
      <xsl:copy-of select="$file/svg:defs"/>
      <svg:svg viewBox="{$file/@viewBox}" width="36" height="36">
        <xsl:copy-of select="$file//*[@id = $id]"/>
      </svg:svg>
      <xsl:copy-of select="node()[not(self::svg:use[contains(@xlink:href, '.svg#')]) and not(self::svg:title)]"/>
    </svg:svg>
  </xsl:template>
</xsl:stylesheet>
