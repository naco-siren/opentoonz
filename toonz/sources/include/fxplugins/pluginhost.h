#pragma once

#ifndef TOONZ_STDFX_PLUGIN_HOST_H__
#define TOONZ_STDFX_PLUGIN_HOST_H__

// The host of third-party fx plugins: the library tnzfxplugins, out of
// toonzqt since step 21f of doc/nexttoonz_core_noqt.md. Here are the plugins
// that are loaded and the fxs made from them; a program loads the plugins and
// makes fxs through fxplugins/pluginloader.h. What a plugin's settings look
// like is data (PluginParamPage); toonzqt builds the widgets
// (toonzqt/pluginpages.h).
//
// The interface a plugin is written against stays where its authors take it
// from: toonz_plugin.h, toonz_hostif.h and toonz_params.h in toonzqt/, which
// the users of this header need in their include path.

#include <map>
#include <memory>
#include <string>
#include <vector>
#include "tzeraryfx.h"
#if defined(_WIN32) || defined(_CYGWIN_)
#include <windows.h>
#endif
#include "toonz_plugin.h"
#include "toonz_hostif.h"

#undef DVAPI
#undef DVVAR
#ifdef TNZFXPLUGINS_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

/* probe で得られる静的な plugin 情報 */
class PluginDescription {
public:
  std::string name_;
  std::string vendor_;
  std::string id_;
  std::string note_;
  std::string url_;
  std::string fullname_;
  int clss_;
  toonz_plugin_version_t plugin_ver_;

public:
  PluginDescription(const toonz::plugin_probe_t *const probe);

  /* 'geometric' is known as 'Zerary' on toonz. we avoid using the word because
   * nobody did not understand a meaning of the word */
  bool is_geometric() const {
    return clss_ & TOONZ_PLUGIN_CLASS_MODIFIER_GEOMETRIC;
  }
};

class PluginInformation;

/* エフェクトのインスタンスを構築するためのクラス */
struct PluginDeclaration final : public TFxDeclaration {
  PluginDeclaration(PluginInformation *pi);
  TPersist *create() const final override;

private:
  PluginInformation *pi_;
};

class Param;

/* A page of a plugin's settings: groups of parameters, by name */
struct PluginParamPage {
  struct Group {
    std::string name_;
    std::vector<std::string> params_;
  };
  std::string name_;
  std::vector<Group> groups_;
};

struct port_description_t {
  bool input_;
  std::string name_;
  int type_;

public:
  port_description_t(bool input, const char *nm, int type)
      : input_(input), name_(nm), type_(type) {}
};

#if defined(_WIN32) || defined(_CYGWIN_)
typedef std::shared_ptr<std::remove_pointer<HMODULE>::type> library_t;
#else
typedef std::shared_ptr<void> library_t;
#endif

class DVAPI PluginInformation {
public:
  /* never deleted: the fx factory keeps it */
  PluginDeclaration *decl_;
  std::unique_ptr<PluginDescription> desc_;

  library_t library_;

  std::unique_ptr<toonz::nodal_rasterfx_handler_t> handler_;
  std::unique_ptr<toonz::host_interface_t> host_;
  int (*ini_)(toonz::host_interface_t *);
  void (*fin_)(void);
  int ref_count_;
  int param_page_num_;
  std::unique_ptr<toonz_param_page_t[]> param_pages_;

  /* once for each fx made (known issue 120) */
  std::vector<PluginParamPage> ui_pages_;
  std::map<std::string, port_description_t> port_mapper_;

  std::vector<std::shared_ptr<void>>
      param_resources_; /* deep-copy に使う scratch area */
  std::vector<std::shared_ptr<std::string>>
      param_string_tbl_; /* shared_ptr< void > では non-virtual destructor
                            が呼ばれないので  */

public:
  PluginInformation()
      : decl_(NULL)
      , library_(NULL)
      , ini_(NULL)
      , fin_(NULL)
      , ref_count_(1)
      , param_page_num_(0) {}

  ~PluginInformation();

  void add_ref();
  void release();
};

/* The loaded plugins, by their ids. Filled by PluginLoader::load() on the main
   thread; used there. */
typedef std::map<std::string, PluginInformation *> PluginTable;
DVAPI PluginTable &pluginTable();

class DVAPI RasterFxPluginHost final : public TRasterFx, public TPluginInterface {
  PluginInformation *pi_;

  std::vector<std::shared_ptr<TFxPort>> inputs_;
  std::vector<std::shared_ptr<Param>> params_;
  void *user_data_;

  static bool validateKeyName(const char *name);

protected:
  virtual RasterFxPluginHost *newInstance(PluginInformation *pi) const;

public:
  RasterFxPluginHost(PluginInformation *pinfo);
  ~RasterFxPluginHost();

  void notify();

  const TPersistDeclaration *getDeclaration() const override;
  std::string getPluginId() const override;

  bool doGetBBox(double frame, TRectD &bbox,
                 const TRenderSettings &info) override;
  void doCompute(TTile &tile, double frame,
                 const TRenderSettings &info) override;
  int getMemoryRequirement(const TRectD &rect, double frame,
                           const TRenderSettings &info) override;
  bool canHandle(const TRenderSettings &info, double frame) override;
  bool addInputPort(const std::string &nm, std::shared_ptr<TFxPort> port);
  bool addOutputPort(const std::string &nm, TRasterFxPort *port);

  TFx *clone(bool recursive) const override;

  const PluginInformation *getPluginInformation() const { return pi_; }
  std::string getUrl() const;

  // setup
  bool setParamStructure(int n, toonz_param_page_t *descs, int &err,
                         void *&pos);
  bool addPortDesc(port_description_t &&);

  Param *createParam(const toonz_param_desc_t *);
  Param *getParam(const char *name) const;

  bool isPlugin() const override { return true; }
  bool isPluginZerary() const override {
    return pi_ ? pi_->desc_->is_geometric() : false;
  }

  bool isZerary() const override { return isPluginZerary(); };
  void callStartRenderHandler() override;
  void callEndRenderHandler() override;
  void callStartRenderFrameHandler(const TRenderSettings *rs,
                                   double frame) override;
  void callEndRenderFrameHandler(const TRenderSettings *rs,
                                 double frame) override;
  void *getUserData();
  void setUserData(void *user_data);

  void createParamsByDesc();
  void createPortsByDesc();
};

#endif
