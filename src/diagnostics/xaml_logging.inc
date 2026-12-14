diagnostics::AsyncLog& Logger() {
    static diagnostics::AsyncLog log;
    return log;
}
void Log(std::wstring_view message) noexcept {
    Logger().push(diagnostics::LogFile::events, message);
}
void LogHr(std::wstring_view stage,HRESULT value) noexcept {
    try{Log(std::wstring(stage)+L" HRESULT="+diagnostics::hr(value));}catch(...){}
}
void LogException(std::wstring_view stage) noexcept {
    try {
        throw;
    } catch(hresult_error const& e){
        try{Log(std::wstring(stage)+L" HRESULT="+diagnostics::hr(e.code())+
                L" message="+diagnostics::clean(e.message().c_str()));}catch(...){}
    } catch(std::exception const& e){
        try{Log(std::wstring(stage)+L" exception="+std::wstring(e.what(),e.what()+strlen(e.what())));}catch(...){}
    } catch(...){Log(stage);}
}
// Read-only snapshot of actual XAML elements. Parent and child handles in the
// callback log reconstruct the full observed tree, while the local snapshot
// captures layout of the weather subtree and its ancestors.
void Describe(FrameworkElement const& e,std::wostringstream& s){
    s<<L"class="<<diagnostics::clean(get_class_name(e).c_str())
     <<L" name="<<diagnostics::clean(e.Name().c_str())
     <<L" actual="<<e.ActualWidth()<<L"x"<<e.ActualHeight()
     <<L" width="<<e.Width()<<L" height="<<e.Height()
     <<L" minWidth="<<e.MinWidth()<<L" maxWidth="<<e.MaxWidth()
     <<L" minHeight="<<e.MinHeight()<<L" maxHeight="<<e.MaxHeight()
     <<L" visibility="<<static_cast<int>(e.Visibility())<<L" opacity="<<e.Opacity()
     <<L" clip="<<static_cast<bool>(e.Clip())
     <<L" column="<<Grid::GetColumn(e)<<L" columnSpan="<<Grid::GetColumnSpan(e)
     <<L" row="<<Grid::GetRow(e)<<L" rowSpan="<<Grid::GetRowSpan(e)
     <<L" visualChildren="<<Media::VisualTreeHelper::GetChildrenCount(e);
    if(auto grid=e.try_as<Grid>()){
        s<<L" columns="<<grid.ColumnDefinitions().Size()<<L" rows="<<grid.RowDefinitions().Size()
         <<L" children="<<grid.Children().Size();
        for(auto const& col:grid.ColumnDefinitions()){
            auto width=col.Width();
            s<<L" [column width="<<width.Value<<L" unit="<<static_cast<int>(width.GridUnitType)
             <<L" actual="<<col.ActualWidth()<<L"]";
        }
        for(auto const& row:grid.RowDefinitions()){
            auto height=row.Height();
            s<<L" [row height="<<height.Value<<L" unit="<<static_cast<int>(height.GridUnitType)
             <<L" actual="<<row.ActualHeight()<<L"]";
        }
    }
}
void TreeLine(std::wstring_view line) noexcept {
    Logger().push(diagnostics::LogFile::tree, line);
}
void DumpElement(FrameworkElement const& e,unsigned depth,unsigned& budget){
    if(!budget||depth>64)return;
    --budget;
    std::wostringstream s;s<<std::wstring(depth*2,L' ');
    Describe(e,s);TreeLine(s.str());
    for(int i=0;i<Media::VisualTreeHelper::GetChildrenCount(e)&&budget;++i){
        if(auto child=Media::VisualTreeHelper::GetChild(e,i).try_as<FrameworkElement>())
            DumpElement(child,depth+1,budget);
    }
}
void DumpWeather(FrameworkElement const& button,std::wstring_view stage) noexcept {
    try{
        TreeLine(std::wstring(L"=== weather snapshot ")+std::wstring(stage)+L" ===");
        unsigned budget=512;
        DumpElement(button,0,budget);
        if(!budget)TreeLine(L"snapshot truncated at 512 elements");
        auto parent=Media::VisualTreeHelper::GetParent(button);
        for(unsigned depth=0;parent&&depth<64;++depth){
            if(auto e=parent.try_as<FrameworkElement>()){
                std::wostringstream s;s<<L"ancestor "<<depth<<L" ";Describe(e,s);TreeLine(s.str());
            }
            parent=Media::VisualTreeHelper::GetParent(parent);
        }
    }catch(...){LogException(L"DumpWeather");}
}
