#!/usr/bin/env python3
# Drop the results of a SARIF file whose every location lies under one of the given directories, and write the rest.
# CodeQL's paths-ignore does not apply to a traced build of a compiled language (the code scanning documentation limits
# it to code analyzed without a build), so the weekly CodeQL job filters the vendored code out of its results here,
# between the analysis and the upload (#321).
#
#   filter-sarif.py <input.sarif> <output.sarif> <directory>...
import json
import sys


def is_excluded( result, directories ):
    uris = [ location.get( 'physicalLocation', {} ).get( 'artifactLocation', {} ).get( 'uri', '' )
             for location in result.get( 'locations', [] ) ]

    # A result with no location stays: there is nothing to say it belongs to the vendored code
    return bool( uris ) and all( any( uri.startswith( directory ) for directory in directories ) for uri in uris )


def main():
    if len( sys.argv ) < 4:
        sys.exit( 'usage: filter-sarif.py <input.sarif> <output.sarif> <directory>...' )

    source, destination = sys.argv[1], sys.argv[2]
    directories = [ directory.rstrip( '/' ) + '/' for directory in sys.argv[3:] ]

    with open( source, encoding = 'utf-8' ) as handle:
        sarif = json.load( handle )

    for run in sarif.get( 'runs', [] ):
        results = run.get( 'results', [] )
        kept = [ result for result in results if not is_excluded( result, directories ) ]
        print( '%s: kept %d of %d results, dropped %d under %s'
               % ( run.get( 'tool', {} ).get( 'driver', {} ).get( 'name', 'run' ), len( kept ), len( results ),
                   len( results ) - len( kept ), ', '.join( directories ) ) )
        run['results'] = kept

    with open( destination, 'w', encoding = 'utf-8' ) as handle:
        json.dump( sarif, handle )


if __name__ == '__main__':
    main()
