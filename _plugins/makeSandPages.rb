require 'csv'

module SandPlugin
    class SandPageGenerator < Jekyll::Generator
      safe true
  
      def generate(site)
        site.data['json'].each do |page|
          site.pages << SandPage.new(site, page)
        end
      end
    end
  
    # Subclass of `Jekyll::Page` with custom method definitions.
    class SandPage < Jekyll::Page
      def initialize(site, page)
        
        @site = site             # the current site instance.
        @base = site.source      # path to the source directory.
        @dir  = 'sands/' + page[0]          # the directory the page will reside in.
  
        # All pages have the same filename, so define attributes straight away.
        @basename = 'index'      # filename without the extension.
        @ext      = '.html'      # the extension.
        @name     = 'index.html' # basically @basename + @ext.

        summary_path = File.join(site.source, 'assets', 'sands', "#{page[0]}.csv")
        summary = CSV.read(summary_path, headers: true, encoding: 'bom|utf-8')
        mesh_archive_count = (site.data['mesh_counts'] || {}).fetch(page[0], summary.size)
        mesh_repair_id = (site.data['mesh_repairs'] || {})[page[0]]
        mesh_count = mesh_archive_count + (mesh_repair_id ? 1 : 0)
  
        # Initialize data hash with a key pointing to all posts under current category.
        # This allows accessing the list in a template via `page.linked_docs`.
        @data = {
          'data' => page[1].merge('number_of_particles' => mesh_count),
          'summary_particle_count' => summary.size,
          'summary_has_mesh_ids' => summary.headers.include?('Mesh ID'),
          'mesh_archive_count' => mesh_archive_count,
          'mesh_repair_id' => mesh_repair_id,
          'layout' => 'sand',
          'image' => page[1]["image"],
          'title' => page[1]["title"],
          'description' => page[1]["description"],
        }

        
  
        # Look up front matter defaults scoped to type `categories`, if given key
        # doesn't exist in the `data` hash.
        data.default_proc = proc do |_, key|
          site.frontmatter_defaults.find(relative_path, :categories, key)
        end
      end
  
      # Placeholders that are used in constructing page URL.
      def url_placeholders
        {
          :path   => @dir,
          :basename   => basename,
          :output_ext => output_ext,
        }
      end
    end
  end
